#include "catch2/catch_all.hpp"

#include "google_sheets_client_detail.hpp"
#include "gsheetpp/google_sheets_client.hpp"

#include <jwt-cpp/traits/nlohmann-json/defaults.h>

#include <atomic>
#include <chrono>
#include <format>
#include <mutex>
#include <thread>

/**
 * @file test_google_sheets_client.cpp
 * @brief Google Sheets クライアントの主要挙動を検証するテストです。
 */

namespace {

/**
 * @brief JWT 署名テスト用の固定秘密鍵を返します。
 * @return テスト専用 PEM 文字列です。
 */
auto make_test_private_key() -> std::string {
  return "-----BEGIN PRIVATE KEY-----\n"
         "MIIEvgIBADANBgkqhkiG9w0BAQEFAASCBKgwggSkAgEAAoIBAQCdq5V0dNbfQpFb\n"
         "QWkAHLJyJXDScZulLGzEkR/Yzim7c+RjCNVym/0RplAnDd1mnNbmunXETwv7GJTe\n"
         "OWGkR0qu+DiIROtlX/a0DY3MK8WWJPtpMU2Akg9rgjk0u9Mz7/CUtXun3786LLBg\n"
         "tCD8fX53Z0QiogsPRBLKx4rZhgylwYjT0rC02UhmnEB7IASiZmXAjF7EVfNWDn4t\n"
         "eU189n8JgJOF6SlzU8apN5VHUPOIAS1gWw5BR0YY6tXxYP19OeYFtO+MpyTFKSYM\n"
         "eTR8ThERYQSgBT/BDBPqrABEgJYT7UfO66fAkNoddFzluDt3dU9QmTWao2JzxR/u\n"
         "04C72PTJAgMBAAECggEAObeCZdeRgrfVCvFGVR6sKgHPq5Gf9tZs2IYBgPVzLGYP\n"
         "sDsfG63DdY8Kn0lBh1sZheuyyZJgIeJNOI4L0r2wNp2x4BxOiVUYM7AUfK13Tm+q\n"
         "QsckBlExaNsKQuYQud33FRDcO8c5sruCM1wtCRCNV3tLY1wrLULvmCB0kQ0zmwdK\n"
         "zYXIzCkKgTYk6KdqiNLiEovi3VCcsWXf5Af7pmgGFsSvTWxlFKTTrvcBcN8kDfNT\n"
         "Am0ZPOEBH6jCvoWiJapIhF5HTRzzSysrLYeydd7ZDN/R/iwZHywKLrTnD/0+SRu5\n"
         "gl+cNTfu2n9S1qRHXX586GWXDT70T/lhQ/eYA8G9wwKBgQDVEWQgZ7107q1V/8wE\n"
         "oEpOCsvdX0WR7pTZJM7DM1v1XB/83nf5X9I7MfdQ+FO42JcrZEMAYlxXYz5rTO38\n"
         "IfDYMj09bw4XKAWL6adCVT7KeG6Q4NQAP+uWRkzaaQ968tbLYS6GPC08bqtGzcqq\n"
         "OdkNQYER5iujGBwJSZdEUKQ6jwKBgQC9cKIcgFSoTrBNny8mxIdmc4NK9zvtpXIW\n"
         "KupuIjBaEOLBsElEmI07M5yQ0fUdZIQzK2b2sv0Hv0XwkHrfjwYfzgyGtSSmmITb\n"
         "tN5bM5FoewGFVn/R7W9KofFxYwywoUhQATQyI4375DZ29XcRKQ9QCKISa3vwxpSt\n"
         "hdZzsLPnJwKBgQDCnwMdkoT9BXMxZdketKeKx9PV3st2dD5kZnmy1fv+j+rsGO3v\n"
         "zLYEuixVOq+G3difmxKUjEQa0p1Wd8u+jeYoJSPJNOLjBfyjA4dzUNhtKzqbfbJI\n"
         "lBqGhqp2qpaoUJ8g4SEVHmyXkeNDZoDjorl/oUDbb6qWbFRXq2/Px/VrQwKBgQCo\n"
         "mg4t/6lZAm+3Je35OwCnFjfMCK61m4ImaJus2ZDfGBg4+oS7IGrSPeUinzrgpg1i\n"
         "3UYOWs8IjhvZNz2kqs5wkBpl6eJsw2G7iQY9dW/85T09RvcMB539dpRErjslGOYb\n"
         "Dnc+CJbdkQdIaL9H7ptKR+S3MCJm8NZyeaOb47C6EQKBgHxlzBosJiV1jA1qg8OM\n"
         "lLXWoIz0jeJMFo3BX/ixQD94jbHW6Ku5ansCpEF3I1Qo4u+rAkW5lLgRpiXGV0rN\n"
         "2lYjkCsStnLIoyMHF8sSIFTB2WWJmElTKpLlrZa/9qNDhEKpRpp12FLPQWAF3kZE\n"
         "2WuBJ7t7eINKho30RYppYJJM\n"
         "-----END PRIVATE KEY-----\n";
}

}  // namespace

/**
 * @brief RAII ガードが例外時でも refresh 状態を解除することを検証します。
 */
TEST_CASE("refresh guard clears flag and notifies on exception", "[client]") {
  auto mutex               = std::mutex{};
  auto cv                  = std::condition_variable{};
  auto refresh_in_progress = true;
  auto released            = std::atomic_bool{false};

  auto waiter = std::thread{[&] {
    auto lock = std::unique_lock{mutex};
    cv.wait(lock, [&] { return !refresh_in_progress; });
    released = true;
  }};

  try {
    auto guard = gsheetpp::detail::RefreshInProgressGuard{mutex, cv, refresh_in_progress};
    throw 1;
  } catch (int const) {
  }

  waiter.join();

  CHECK_FALSE(refresh_in_progress);
  CHECK(released.load());
}

/**
 * @brief サービスアカウント JSON の解析とバリデーションを検証します。
 */
TEST_CASE("service account JSON is parsed into config", "[service-account]") {
  auto const json = R"({
    "client_email":"svc@example.iam.gserviceaccount.com",
    "private_key":"-----BEGIN PRIVATE KEY-----\nabc\n-----END PRIVATE KEY-----\n",
    "token_uri":"https://oauth2.googleapis.com/token",
    "project_id":"demo-project"
  })";

  auto parsed = gsheetpp::parse_service_account_config(json);

  REQUIRE(parsed.has_value());
  CHECK(parsed->client_email == "svc@example.iam.gserviceaccount.com");
  CHECK(parsed->token_uri == "https://oauth2.googleapis.com/token");
  CHECK(parsed->scopes == std::vector<std::string>{"https://www.googleapis.com/auth/spreadsheets"});
}

TEST_CASE("service account JSON ignores extra Google fields", "[service-account]") {
  auto const json = R"({
    "type":"service_account",
    "project_id":"demo-project",
    "private_key_id":"private-key-id",
    "private_key":"-----BEGIN PRIVATE KEY-----\nabc\n-----END PRIVATE KEY-----\n",
    "client_email":"svc@example.iam.gserviceaccount.com",
    "client_id":"123456789012345678901",
    "auth_uri":"https://accounts.google.com/o/oauth2/auth",
    "token_uri":"https://oauth2.googleapis.com/token",
    "auth_provider_x509_cert_url":"https://www.googleapis.com/oauth2/v1/certs",
    "client_x509_cert_url":"https://www.googleapis.com/robot/v1/metadata/x509/svc%40example.iam.gserviceaccount.com",
    "universe_domain":"googleapis.com"
  })";

  auto parsed = gsheetpp::parse_service_account_config(json);

  REQUIRE(parsed.has_value());
  CHECK(parsed->client_email == "svc@example.iam.gserviceaccount.com");
  CHECK(parsed->token_uri == "https://oauth2.googleapis.com/token");
  CHECK(parsed->project_id == "demo-project");
}

TEST_CASE("service account JSON parses a non-null-terminated string_view", "[service-account]") {
  auto const json = std::string{R"({
    "client_email":"svc@example.iam.gserviceaccount.com",
    "private_key":"-----BEGIN PRIVATE KEY-----\nabc\n-----END PRIVATE KEY-----\n",
    "token_uri":"https://oauth2.googleapis.com/token"
  })"};
  auto const padded = json + "trailing-data";
  auto const view   = std::string_view{padded}.substr(0, json.size());

  auto const parsed = gsheetpp::parse_service_account_config(view);

  REQUIRE(parsed.has_value());
  CHECK(parsed->client_email == "svc@example.iam.gserviceaccount.com");
}

TEST_CASE("service account JSON requires client_email", "[service-account]") {
  auto const json = R"({
    "private_key":"-----BEGIN PRIVATE KEY-----\nabc\n-----END PRIVATE KEY-----\n",
    "token_uri":"https://oauth2.googleapis.com/token"
  })";

  auto parsed = gsheetpp::parse_service_account_config(json);

  REQUIRE_FALSE(parsed.has_value());
  CHECK(parsed.error().kind == gsheetpp::GoogleSheetsErrorKind::configuration);
  CHECK(parsed.error().message == "client_email is required");
}

TEST_CASE("service account JSON requires private_key", "[service-account]") {
  auto const json = R"({
    "client_email":"svc@example.iam.gserviceaccount.com",
    "token_uri":"https://oauth2.googleapis.com/token"
  })";

  auto parsed = gsheetpp::parse_service_account_config(json);

  REQUIRE_FALSE(parsed.has_value());
  CHECK(parsed.error().kind == gsheetpp::GoogleSheetsErrorKind::configuration);
  CHECK(parsed.error().message == "private_key is required");
}

TEST_CASE("service account JSON requires token_uri", "[service-account]") {
  auto const json = R"({
    "client_email":"svc@example.iam.gserviceaccount.com",
    "private_key":"-----BEGIN PRIVATE KEY-----\nabc\n-----END PRIVATE KEY-----\n"
  })";

  auto parsed = gsheetpp::parse_service_account_config(json);

  REQUIRE_FALSE(parsed.has_value());
  CHECK(parsed.error().kind == gsheetpp::GoogleSheetsErrorKind::configuration);
  CHECK(parsed.error().message == "token_uri is required");
}

/**
 * @brief 各種レスポンス JSON の変換処理を検証します。
 */
TEST_CASE("token response is parsed", "[responses]") {
  auto const json = R"({
    "access_token":"token-value",
    "token_type":"Bearer",
    "expires_in":3600
  })";

  auto parsed = gsheetpp::detail::parse_token_response(json);

  REQUIRE(parsed.has_value());
  CHECK(parsed->access_token == "token-value");
  CHECK(parsed->token_type == "Bearer");
  CHECK(parsed->expires_in_seconds == 3600);
}

TEST_CASE("token response requires a non-empty access_token", "[responses]") {
  auto const parsed = gsheetpp::detail::parse_token_response(R"({"token_type":"Bearer","expires_in":3600})");

  REQUIRE_FALSE(parsed.has_value());
  CHECK(parsed.error().kind == gsheetpp::GoogleSheetsErrorKind::serialization);
  CHECK(parsed.error().message == "access_token is required in token response");
}

TEST_CASE("token response ignores unknown fields", "[responses]") {
  auto const json = R"({
    "access_token":"token-value",
    "token_type":"Bearer",
    "expires_in":3600,
    "scope":"https://www.googleapis.com/auth/spreadsheets",
    "unexpected":"value"
  })";

  auto parsed = gsheetpp::detail::parse_token_response(json);

  REQUIRE(parsed.has_value());
  CHECK(parsed->access_token == "token-value");
  CHECK(parsed->token_type == "Bearer");
  CHECK(parsed->expires_in_seconds == 3600);
}

TEST_CASE("oauth token response preserves refresh token and ignores unknown fields", "[responses]") {
  auto const json = R"({
    "access_token":"oauth-token",
    "token_type":"Bearer",
    "expires_in":3600,
    "refresh_token":"refresh-123",
    "scope":"https://www.googleapis.com/auth/spreadsheets",
    "unexpected":"value"
  })";

  auto parsed = gsheetpp::detail::parse_oauth_token_response(json);

  REQUIRE(parsed.has_value());
  CHECK(parsed->token.access_token == "oauth-token");
  CHECK(parsed->token.token_type == "Bearer");
  CHECK(parsed->token.expires_in_seconds == 3600);
  REQUIRE(parsed->refresh_token.has_value());
  CHECK(*parsed->refresh_token == "refresh-123");
}

TEST_CASE("oauth token response requires a non-empty access_token", "[responses]") {
  auto const parsed = gsheetpp::detail::parse_oauth_token_response(R"({"access_token":"","token_type":"Bearer","expires_in":3600})");

  REQUIRE_FALSE(parsed.has_value());
  CHECK(parsed.error().kind == gsheetpp::GoogleSheetsErrorKind::serialization);
  CHECK(parsed.error().message == "access_token is required in OAuth token response");
}

TEST_CASE("token error response is parsed into authentication error", "[responses]") {
  auto const json = R"({
    "error":"invalid_grant",
    "error_description":"bad assertion"
  })";

  auto parsed = gsheetpp::detail::parse_token_error_response(json, 400);

  REQUIRE_FALSE(parsed.has_value());
  CHECK(parsed.error().kind == gsheetpp::GoogleSheetsErrorKind::authentication);
  CHECK(parsed.error().http_status == 400);
  CHECK(parsed.error().response_body == json);
}

TEST_CASE("read values response is parsed", "[responses]") {
  auto const json = R"({
    "range":"Sheet1!A1:B2",
    "majorDimension":"ROWS",
    "values":[["name","value"],["foo","42"]]
  })";

  auto parsed = gsheetpp::detail::parse_read_values_response(json);

  REQUIRE(parsed.has_value());
  CHECK(parsed->range == "Sheet1!A1:B2");
  CHECK(parsed->major_dimension == "ROWS");
  REQUIRE(parsed->values.size() == 2);
  CHECK(parsed->values[1][0] == "foo");
}

TEST_CASE("write values response is parsed", "[responses]") {
  auto const json = R"({
    "spreadsheetId":"spreadsheet-id",
    "updatedRange":"Sheet1!C1:D2",
    "updatedRows":2,
    "updatedColumns":2,
    "updatedCells":4
  })";

  auto parsed = gsheetpp::detail::parse_write_values_response(json);

  REQUIRE(parsed.has_value());
  CHECK(parsed->spreadsheet_id == "spreadsheet-id");
  CHECK(parsed->updated_range == "Sheet1!C1:D2");
  CHECK(parsed->updated_cells == 4);
  STATIC_REQUIRE(std::same_as<decltype(gsheetpp::WriteValuesResult::updated_rows), std::int64_t>);
  STATIC_REQUIRE(std::same_as<decltype(gsheetpp::WriteValuesResult::updated_columns), std::int64_t>);
  STATIC_REQUIRE(std::same_as<decltype(gsheetpp::WriteValuesResult::updated_cells), std::int64_t>);
  STATIC_REQUIRE(std::same_as<decltype(gsheetpp::GoogleSheetsError::http_status), std::optional<std::int64_t>>);
  STATIC_REQUIRE(std::same_as<decltype(gsheetpp::TokenInfo::expires_in_seconds), std::int64_t>);
}

TEST_CASE("get_sheets_response is parsed", "[responses]") {
  auto const json = R"({
    "sheets": [
      {
        "properties": {
          "sheetId": 0,
          "title": "Sheet1"
        }
      },
      {
        "properties": {
          "sheetId": 12345,
          "title": "Data"
        }
      }
    ]
  })";

  auto parsed = gsheetpp::detail::parse_get_sheets_response(json);

  REQUIRE(parsed.has_value());
  REQUIRE(parsed->size() == 2);
  CHECK(parsed->at(0).title == "Sheet1");
  CHECK(parsed->at(0).sheet_id == 0);
  CHECK(parsed->at(1).title == "Data");
  CHECK(parsed->at(1).sheet_id == 12345);
}

TEST_CASE("malformed JSON becomes serialization error", "[responses]") {
  auto parsed = gsheetpp::detail::parse_read_values_response("{");

  REQUIRE_FALSE(parsed.has_value());
  CHECK(parsed.error().kind == gsheetpp::GoogleSheetsErrorKind::serialization);
}

TEST_CASE("api error payload message is parsed", "[responses]") {
  auto const json = R"({
    "error": {
      "code": 403,
      "message": "The caller does not have permission",
      "status": "PERMISSION_DENIED"
    }
  })";

  auto parsed = gsheetpp::detail::parse_api_error_response(json);

  REQUIRE(parsed.has_value());
  CHECK(*parsed == "The caller does not have permission");
}

/**
 * @brief JWT とリクエスト本文の組み立て処理を検証します。
 */
TEST_CASE("jwt assertion contains required claims", "[jwt]") {
  auto const config = gsheetpp::ServiceAccountConfig{
      .client_email = "svc@example.iam.gserviceaccount.com",
      .private_key  = make_test_private_key(),
      .token_uri    = "https://oauth2.googleapis.com/token",
      .project_id   = "demo-project",
  };
  auto const issued_at = std::chrono::system_clock::from_time_t(1'700'000'000);

  auto const jwt_token = gsheetpp::detail::build_jwt_assertion(config, issued_at);

  REQUIRE(jwt_token.has_value());
  auto const decoded = jwt::decode(jwt_token.value());
  CHECK(decoded.get_issuer() == config.client_email);
  CHECK(decoded.get_payload_claim("scope").as_string() == "https://www.googleapis.com/auth/spreadsheets");
  CHECK(decoded.get_audience().contains(config.token_uri));
  CHECK(decoded.get_issued_at().time_since_epoch() == issued_at.time_since_epoch());
  CHECK(decoded.get_expires_at().time_since_epoch() == (issued_at + std::chrono::hours{1}).time_since_epoch());
}

TEST_CASE("jwt assertion joins configured service account scopes", "[jwt]") {
  auto const config = gsheetpp::ServiceAccountConfig{
      .client_email = "svc@example.iam.gserviceaccount.com",
      .private_key  = make_test_private_key(),
      .token_uri    = "https://oauth2.googleapis.com/token",
      .project_id   = "demo-project",
      .scopes       = {"https://www.googleapis.com/auth/spreadsheets", "https://www.googleapis.com/auth/drive.readonly"},
  };
  auto const issued_at = std::chrono::system_clock::from_time_t(1'700'000'000);

  auto const jwt_token = gsheetpp::detail::build_jwt_assertion(config, issued_at);

  REQUIRE(jwt_token.has_value());
  auto const decoded = jwt::decode(jwt_token.value());
  CHECK(decoded.get_payload_claim("scope").as_string() == "https://www.googleapis.com/auth/spreadsheets https://www.googleapis.com/auth/drive.readonly");
}

TEST_CASE("jwt assertion skips blank scopes and falls back when none remain", "[jwt]") {
  auto const issued_at = std::chrono::system_clock::from_time_t(1'700'000'000);
  auto const base      = gsheetpp::ServiceAccountConfig{
      .client_email = "svc@example.iam.gserviceaccount.com",
      .private_key  = make_test_private_key(),
      .token_uri    = "https://oauth2.googleapis.com/token",
  };

  auto with_blank = base;
  with_blank.scopes = {"", "   ", "https://www.googleapis.com/auth/drive.readonly"};
  auto const token_with_blank = gsheetpp::detail::build_jwt_assertion(with_blank, issued_at);
  REQUIRE(token_with_blank.has_value());
  CHECK(jwt::decode(*token_with_blank).get_payload_claim("scope").as_string() == "https://www.googleapis.com/auth/drive.readonly");

  auto empty = base;
  empty.scopes.clear();
  auto const token_empty = gsheetpp::detail::build_jwt_assertion(empty, issued_at);
  REQUIRE(token_empty.has_value());
  CHECK(jwt::decode(*token_empty).get_payload_claim("scope").as_string() == "https://www.googleapis.com/auth/spreadsheets");
}

TEST_CASE("token request body includes JWT bearer grant type", "[requests]") {
  auto const body = gsheetpp::detail::build_token_request_body("signed.jwt.token");

  CHECK(body.find("grant_type=urn%3Aietf%3Aparams%3Aoauth%3Agrant-type%3Ajwt-bearer") != std::string::npos);
  CHECK(body.find("assertion=signed.jwt.token") != std::string::npos);
}

TEST_CASE("values URL percent-encodes spreadsheet id and range", "[requests]") {
  auto const url = gsheetpp::detail::build_values_url("spreadsheet/id", "Sheet1!A1:B2", "valueInputOption=RAW");

  CHECK(url == "https://sheets.googleapis.com/v4/spreadsheets/spreadsheet%2Fid/values/Sheet1%21A1%3AB2?valueInputOption=RAW");
}

TEST_CASE("values URL percent-encodes non-ASCII bytes", "[requests]") {
  auto const url = gsheetpp::detail::build_values_url("spreadsheet-id", "\xE3\x82\xB7\xE3\x83\xBC\xE3\x83\x88"
                                                                      "1!A1");

  CHECK(url == "https://sheets.googleapis.com/v4/spreadsheets/spreadsheet-id/values/%E3%82%B7%E3%83%BC%E3%83%881%21A1");
}

TEST_CASE("append query parameter percent-encodes key and value", "[requests]") {
  auto const url = gsheetpp::detail::append_query_parameter("https://example.com/path?existing=1", "api key", "value with space");

  CHECK(url == "https://example.com/path?existing=1&api%20key=value%20with%20space");
}

TEST_CASE("write values request body serializes values and major dimension", "[requests]") {
  auto const values = std::vector<std::vector<std::string>>{
      {"demo", "123"},
      {"next", "456"},
  };

  auto const body = gsheetpp::detail::build_write_values_request_body(values);
  REQUIRE(body.has_value());

  CHECK(body->find("\"majorDimension\":\"ROWS\"") != std::string::npos);
  CHECK(body->find("\"demo\"") != std::string::npos);
  CHECK(body->find("\"456\"") != std::string::npos);
}

TEST_CASE("write values request body accepts span without copying rows", "[requests]") {
  auto const values = std::vector<std::vector<std::string>>{
      {"demo", "123"},
      {"next", "456"},
  };

  auto const body = gsheetpp::detail::build_write_values_request_body(std::span<std::vector<std::string> const>{values.data(), values.size()});
  REQUIRE(body.has_value());

  CHECK(body->find("\"majorDimension\":\"ROWS\"") != std::string::npos);
  CHECK(body->find("\"demo\"") != std::string::npos);
  CHECK(body->find("\"456\"") != std::string::npos);
}

/**
 * @brief サービスアカウント利用時のクライアント挙動を検証します。
 */
TEST_CASE("authenticate_async returns token info from transport", "[client]") {
  auto const config = gsheetpp::ServiceAccountConfig{
      .client_email = "svc@example.iam.gserviceaccount.com",
      .private_key  = make_test_private_key(),
      .token_uri    = "https://oauth2.googleapis.com/token",
      .project_id   = "demo-project",
  };

  auto client =
      gsheetpp::detail::make_google_sheets_client_for_test(config, [](gsheetpp::detail::HttpRequest const& request) -> std::expected<gsheetpp::detail::HttpResponse, gsheetpp::GoogleSheetsError> {
        CHECK(request.url == "https://oauth2.googleapis.com/token");
        return gsheetpp::detail::HttpResponse{
            .status_code = 200,
            .body        = R"({"access_token":"token-value","token_type":"Bearer","expires_in":3600})",
        };
      });

  auto result = client.authenticate_async().get();

  REQUIRE(result.has_value());
  CHECK(result->access_token == "token-value");
}

TEST_CASE("read_values_async auto-authenticates when no cached token exists", "[client]") {
  auto const config = gsheetpp::ServiceAccountConfig{
      .client_email = "svc@example.iam.gserviceaccount.com",
      .private_key  = make_test_private_key(),
      .token_uri    = "https://oauth2.googleapis.com/token",
      .project_id   = "demo-project",
  };
  auto token_requests = 0;
  auto read_requests  = 0;

  auto client =
      gsheetpp::detail::make_google_sheets_client_for_test(config, [&](gsheetpp::detail::HttpRequest const& request) -> std::expected<gsheetpp::detail::HttpResponse, gsheetpp::GoogleSheetsError> {
        if (request.url == "https://oauth2.googleapis.com/token") {
          ++token_requests;
          return gsheetpp::detail::HttpResponse{
              .status_code = 200,
              .body        = R"({"access_token":"token-value","token_type":"Bearer","expires_in":3600})",
          };
        }

        ++read_requests;
        CHECK(request.method == "GET");
        CHECK(request.headers.at(0) == "Authorization: Bearer token-value");
        return gsheetpp::detail::HttpResponse{
            .status_code = 200,
            .body        = R"({"range":"Sheet1!A1:B2","majorDimension":"ROWS","values":[["a","b"]]})",
        };
      });

  auto result = client.read_values_async("spreadsheet-id", "Sheet1!A1:B2").get();

  REQUIRE(result.has_value());
  CHECK(token_requests == 1);
  CHECK(read_requests == 1);
}

TEST_CASE("get_sheets_async returns sheet metadata from transport", "[client]") {
  auto const config = gsheetpp::ServiceAccountConfig{
      .client_email = "svc@example.iam.gserviceaccount.com",
      .private_key  = make_test_private_key(),
      .token_uri    = "https://oauth2.googleapis.com/token",
      .project_id   = "demo-project",
  };

  auto client =
      gsheetpp::detail::make_google_sheets_client_for_test(config, [](gsheetpp::detail::HttpRequest const& request) -> std::expected<gsheetpp::detail::HttpResponse, gsheetpp::GoogleSheetsError> {
        if (request.url == "https://oauth2.googleapis.com/token") {
          return gsheetpp::detail::HttpResponse{
              .status_code = 200,
              .body        = R"({"access_token":"token-value","token_type":"Bearer","expires_in":3600})",
          };
        }

        CHECK(request.method == "GET");
        CHECK(request.url.find("/spreadsheets/spreadsheet-id") != std::string::npos);
        // fields=sheets(properties(title,sheetId)) is percent-encoded
        CHECK(request.url.find("fields=sheets%28properties%28title%2CsheetId%29%29") != std::string::npos);
        return gsheetpp::detail::HttpResponse{
            .status_code = 200,
            .body        = R"({
              "sheets": [
                {
                  "properties": {
                    "sheetId": 0,
                    "title": "Sheet1"
                  }
                }
              ]
            })",
        };
      });

  auto result = client.get_sheets_async("spreadsheet-id").get();

  REQUIRE(result.has_value());
  REQUIRE(result->size() == 1);
  CHECK(result->at(0).title == "Sheet1");
  CHECK(result->at(0).sheet_id == 0);
}

TEST_CASE("write_values_async uses RAW input option", "[client]") {
  auto const config = gsheetpp::ServiceAccountConfig{
      .client_email = "svc@example.iam.gserviceaccount.com",
      .private_key  = make_test_private_key(),
      .token_uri    = "https://oauth2.googleapis.com/token",
      .project_id   = "demo-project",
  };

  auto client =
      gsheetpp::detail::make_google_sheets_client_for_test(config, [](gsheetpp::detail::HttpRequest const& request) -> std::expected<gsheetpp::detail::HttpResponse, gsheetpp::GoogleSheetsError> {
        if (request.url == "https://oauth2.googleapis.com/token") {
          return gsheetpp::detail::HttpResponse{
              .status_code = 200,
              .body        = R"({"access_token":"token-value","token_type":"Bearer","expires_in":3600})",
          };
        }

        CHECK(request.method == "PUT");
        CHECK(request.url.find("valueInputOption=RAW") != std::string::npos);
        return gsheetpp::detail::HttpResponse{
            .status_code = 200,
            .body        = R"({
              "spreadsheetId":"spreadsheet-id",
              "updatedRange":"Sheet1!C1:D2",
              "updatedRows":1,
              "updatedColumns":2,
              "updatedCells":2
            })",
        };
      });

  auto const values = std::vector<std::vector<std::string>>{{"demo", "123"}};
  auto       result = client.write_values_async("spreadsheet-id", "Sheet1!C1:D2", values).get();

  REQUIRE(result.has_value());
  CHECK(result->updated_cells == 2);
}

TEST_CASE("network failures surface as network errors", "[client]") {
  auto const config = gsheetpp::ServiceAccountConfig{
      .client_email = "svc@example.iam.gserviceaccount.com",
      .private_key  = make_test_private_key(),
      .token_uri    = "https://oauth2.googleapis.com/token",
      .project_id   = "demo-project",
  };

  auto client = gsheetpp::detail::make_google_sheets_client_for_test(config, [](gsheetpp::detail::HttpRequest const&) -> std::expected<gsheetpp::detail::HttpResponse, gsheetpp::GoogleSheetsError> {
    return std::unexpected{gsheetpp::GoogleSheetsError{
        .kind    = gsheetpp::GoogleSheetsErrorKind::network,
        .message = "dns failure",
    }};
  });

  auto result = client.authenticate_async().get();

  REQUIRE_FALSE(result.has_value());
  CHECK(result.error().kind == gsheetpp::GoogleSheetsErrorKind::network);
}

TEST_CASE("read_values_async falls back to generic http error for malformed API error payload", "[client]") {
  auto const config = gsheetpp::ServiceAccountConfig{
      .client_email = "svc@example.iam.gserviceaccount.com",
      .private_key  = make_test_private_key(),
      .token_uri    = "https://oauth2.googleapis.com/token",
      .project_id   = "demo-project",
  };

  auto client =
      gsheetpp::detail::make_google_sheets_client_for_test(config, [](gsheetpp::detail::HttpRequest const& request) -> std::expected<gsheetpp::detail::HttpResponse, gsheetpp::GoogleSheetsError> {
        if (request.url == "https://oauth2.googleapis.com/token") {
          return gsheetpp::detail::HttpResponse{
              .status_code = 200,
              .body        = R"({"access_token":"token-value","token_type":"Bearer","expires_in":3600})",
          };
        }

        return gsheetpp::detail::HttpResponse{
            .status_code = 403,
            .body        = "forbidden",
        };
      });

  auto result = client.read_values_async("spreadsheet-id", "Sheet1!A1:B2").get();

  REQUIRE_FALSE(result.has_value());
  CHECK(result.error().kind == gsheetpp::GoogleSheetsErrorKind::http);
  CHECK(result.error().message == "google sheets request failed");
  CHECK(result.error().http_status == 403);
  CHECK(result.error().response_body == "forbidden");
}

TEST_CASE("failed authenticate_async does not block the next token fetch", "[client]") {
  auto const config = gsheetpp::ServiceAccountConfig{
      .client_email = "svc@example.iam.gserviceaccount.com",
      .private_key  = make_test_private_key(),
      .token_uri    = "https://oauth2.googleapis.com/token",
      .project_id   = "demo-project",
  };
  auto token_requests = 0;

  auto client =
      gsheetpp::detail::make_google_sheets_client_for_test(config, [&](gsheetpp::detail::HttpRequest const& request) -> std::expected<gsheetpp::detail::HttpResponse, gsheetpp::GoogleSheetsError> {
        if (request.url == "https://oauth2.googleapis.com/token") {
          ++token_requests;
          if (token_requests == 1) {
            return gsheetpp::detail::HttpResponse{
                .status_code = 200,
                .body        = "{",
            };
          }

          return gsheetpp::detail::HttpResponse{
              .status_code = 200,
              .body        = R"({"access_token":"token-value","token_type":"Bearer","expires_in":3600})",
          };
        }

        return gsheetpp::detail::HttpResponse{
            .status_code = 200,
            .body        = R"({"range":"Sheet1!A1:B2","majorDimension":"ROWS","values":[["a","b"]]})",
        };
      });

  auto auth_result = client.authenticate_async().get();
  auto read_result = client.read_values_async("spreadsheet-id", "Sheet1!A1:B2").get();

  REQUIRE_FALSE(auth_result.has_value());
  CHECK(auth_result.error().kind == gsheetpp::GoogleSheetsErrorKind::serialization);
  REQUIRE(read_result.has_value());
  CHECK(token_requests == 2);
}

TEST_CASE("concurrent reads share one token refresh", "[client]") {
  auto const config = gsheetpp::ServiceAccountConfig{
      .client_email = "svc@example.iam.gserviceaccount.com",
      .private_key  = make_test_private_key(),
      .token_uri    = "https://oauth2.googleapis.com/token",
      .project_id   = "demo-project",
  };
  auto token_requests = std::atomic_int{0};
  auto read_requests  = std::atomic_int{0};
  auto request_mutex  = std::mutex{};

  auto client =
      gsheetpp::detail::make_google_sheets_client_for_test(config, [&](gsheetpp::detail::HttpRequest const& request) -> std::expected<gsheetpp::detail::HttpResponse, gsheetpp::GoogleSheetsError> {
        auto _ = std::scoped_lock{request_mutex};
        if (request.url == "https://oauth2.googleapis.com/token") {
          ++token_requests;
          std::this_thread::sleep_for(std::chrono::milliseconds{25});
          return gsheetpp::detail::HttpResponse{
              .status_code = 200,
              .body        = R"({"access_token":"token-value","token_type":"Bearer","expires_in":3600})",
          };
        }

        ++read_requests;
        return gsheetpp::detail::HttpResponse{
            .status_code = 200,
            .body        = R"({"range":"Sheet1!A1:B2","majorDimension":"ROWS","values":[["a","b"]]})",
        };
      });

  auto future_a = client.read_values_async("spreadsheet-id", "Sheet1!A1:B2");
  auto future_b = client.read_values_async("spreadsheet-id", "Sheet1!A1:B2");

  auto const result_a = future_a.get();
  auto const result_b = future_b.get();

  REQUIRE(result_a.has_value());
  REQUIRE(result_b.has_value());
  CHECK(token_requests == 1);
  CHECK(read_requests == 2);
}

TEST_CASE("discarding a pending future does not block", "[client]") {
  auto mutex     = std::mutex{};
  auto cv        = std::condition_variable{};
  auto release   = false;
  auto started_p = std::promise<void>{};
  auto done_p    = std::promise<void>{};
  auto started_f = started_p.get_future();
  auto done_f    = done_p.get_future().share();

  struct ReleaseGuard {
    std::mutex&               mutex;
    std::condition_variable&  cv;
    bool&                     release;
    std::shared_future<void>& done;

    ~ReleaseGuard() {
      {
        auto _   = std::scoped_lock{mutex};
        release = true;
      }
      cv.notify_all();
      done.wait();
    }
  } release_guard{mutex, cv, release, done_f};

  auto client = gsheetpp::BasicGoogleSheetsClient{
      gsheetpp::ApiKeyAuth{.api_key = "demo-key"},
      [&](gsheetpp::detail::HttpRequest const&) -> std::expected<gsheetpp::detail::HttpResponse, gsheetpp::GoogleSheetsError> {
        started_p.set_value();
        {
          auto lock = std::unique_lock{mutex};
          cv.wait(lock, [&] { return release; });
        }
        done_p.set_value();
        return gsheetpp::detail::HttpResponse{.status_code = 200, .body = R"({"values":[]})"};
      }};

  auto future = client.read_values_async("spreadsheet-id", "Sheet1!A1:B2");
  started_f.wait();
  auto const destroy_start = std::chrono::steady_clock::now();
  {
    auto discard = std::move(future);
  }
  auto const destroy_elapsed = std::chrono::steady_clock::now() - destroy_start;
  CHECK(destroy_elapsed < std::chrono::milliseconds{250});
}

TEST_CASE("async calls from transport run inline to avoid pool deadlock", "[client]") {
  auto outer_thread = std::thread::id{};
  auto inner_thread = std::thread::id{};
  auto inner_called = false;

  using Client = gsheetpp::BasicGoogleSheetsClient<gsheetpp::ApiKeyAuth>;
  auto client  = std::optional<Client>{};
  client.emplace(gsheetpp::ApiKeyAuth{.api_key = "demo-key"},
      [&](gsheetpp::detail::HttpRequest const& request) -> std::expected<gsheetpp::detail::HttpResponse, gsheetpp::GoogleSheetsError> {
        if (request.url.find("outer-range") != std::string::npos) {
          outer_thread = std::this_thread::get_id();
          auto const inner = client->read_values_async("spreadsheet-id", "inner-range").get();
          REQUIRE(inner.has_value());
          return gsheetpp::detail::HttpResponse{.status_code = 200, .body = R"({"range":"outer-range","values":[]})"};
        }
        inner_thread = std::this_thread::get_id();
        inner_called = true;
        return gsheetpp::detail::HttpResponse{.status_code = 200, .body = R"({"range":"inner-range","values":[]})"};
      });

  auto const result = client->read_values_async("spreadsheet-id", "outer-range").get();

  REQUIRE(result.has_value());
  CHECK(inner_called);
  CHECK(inner_thread == outer_thread);
}

TEST_CASE("async executor bounds concurrent worker threads", "[client]") {
  auto active     = std::atomic_int{0};
  auto max_active = std::atomic_int{0};
  auto client     = gsheetpp::BasicGoogleSheetsClient{
      gsheetpp::ApiKeyAuth{.api_key = "demo-key"},
      [&](gsheetpp::detail::HttpRequest const&) -> std::expected<gsheetpp::detail::HttpResponse, gsheetpp::GoogleSheetsError> {
        auto const current = active.fetch_add(1) + 1;
        auto       expected = max_active.load();
        while (current > expected && !max_active.compare_exchange_weak(expected, current)) {
        }
        std::this_thread::sleep_for(std::chrono::milliseconds{5});
        active.fetch_sub(1);
        return gsheetpp::detail::HttpResponse{.status_code = 200, .body = R"({"values":[]})"};
      }};

  auto futures = std::vector<std::future<std::expected<gsheetpp::ReadValuesResult, gsheetpp::GoogleSheetsError>>>{};
  futures.reserve(16);
  for (auto i = 0; i < 16; ++i) {
    futures.push_back(client.read_values_async("spreadsheet-id", "Sheet1!A1:B2"));
  }
  for (auto& future : futures) {
    auto const result = future.get();
    REQUIRE(result.has_value());
  }
  CHECK(max_active.load() <= 8);
}

/**
 * @brief 認証方式の切り替えと API key 挙動を検証します。
 */
TEST_CASE("copying a moved-from client does not dereference a null impl", "[client]") {
  auto client = gsheetpp::BasicGoogleSheetsClient{
      gsheetpp::ApiKeyAuth{.api_key = "demo-key"},
      [](gsheetpp::detail::HttpRequest const&) -> std::expected<gsheetpp::detail::HttpResponse, gsheetpp::GoogleSheetsError> {
        return gsheetpp::detail::HttpResponse{.status_code = 200, .body = "{}"};
      }};

  auto moved    = std::move(client);
  auto copy     = client;
  auto assigned = moved;
  assigned      = client;

  CHECK(moved.authenticator().api_key == "demo-key");
}

TEST_CASE("set_authenticator rebinds the client type", "[client][auth]") {
  auto client = gsheetpp::GoogleSheetsClient{gsheetpp::ServiceAccountConfig{
      .client_email = "svc@example.iam.gserviceaccount.com",
      .private_key  = make_test_private_key(),
      .token_uri    = "https://oauth2.googleapis.com/token",
      .project_id   = "demo-project",
  }};

  auto api_key_client = client.set_authenticator(gsheetpp::ApiKeyAuth{
      .api_key = "demo-key",
  });

  STATIC_REQUIRE(std::same_as<decltype(api_key_client), gsheetpp::BasicGoogleSheetsClient<gsheetpp::ApiKeyAuth>>);
}

TEST_CASE("api key authenticate_async is a no-op success", "[client][api-key]") {
  auto client = gsheetpp::BasicGoogleSheetsClient{
      gsheetpp::ApiKeyAuth{
          .api_key = "demo-key",
      },
      [](gsheetpp::detail::HttpRequest const&) -> std::expected<gsheetpp::detail::HttpResponse, gsheetpp::GoogleSheetsError> { FAIL("api key authenticate_async should not hit the transport"); }};

  auto result = client.authenticate_async().get();

  REQUIRE(result.has_value());
  CHECK(result->token_type == "ApiKey");
  CHECK(result->access_token.empty());
}

TEST_CASE("api key authenticate_async stays a no-op success even when the key is empty", "[client][api-key]") {
  auto client = gsheetpp::BasicGoogleSheetsClient<gsheetpp::ApiKeyAuth>{
      gsheetpp::ApiKeyAuth{},
      [](gsheetpp::detail::HttpRequest const&) -> std::expected<gsheetpp::detail::HttpResponse, gsheetpp::GoogleSheetsError> { FAIL("api key authenticate_async should not hit the transport"); }};

  auto result = client.authenticate_async().get();

  REQUIRE(result.has_value());
  CHECK(result->token_type == "ApiKey");
}

TEST_CASE("api key reads append the key query parameter without authorization header", "[client][api-key]") {
  auto client = gsheetpp::BasicGoogleSheetsClient{gsheetpp::ApiKeyAuth{
                                                      .api_key = "demo-key",
                                                  },
                                                  [](gsheetpp::detail::HttpRequest const& request) -> std::expected<gsheetpp::detail::HttpResponse, gsheetpp::GoogleSheetsError> {
                                                    CHECK(request.method == "GET");
                                                    CHECK(request.url == "https://sheets.googleapis.com/v4/spreadsheets/spreadsheet-id/values/Sheet1%21A1%3AB2?key=demo-key");
                                                    CHECK(request.headers.empty());
                                                    return gsheetpp::detail::HttpResponse{
                                                        .status_code = 200,
                                                        .body        = R"({"range":"Sheet1!A1:B2","majorDimension":"ROWS","values":[["a","b"]]})",
                                                    };
                                                  }};

  auto result = client.read_values_async("spreadsheet-id", "Sheet1!A1:B2").get();

  REQUIRE(result.has_value());
  CHECK(result->range == "Sheet1!A1:B2");
}

TEST_CASE("api key writes fail before issuing an HTTP request", "[client][api-key]") {
  auto       transport_called = false;
  auto       client           = gsheetpp::BasicGoogleSheetsClient{gsheetpp::ApiKeyAuth{
                                                                      .api_key = "demo-key",
                                                  },
                                                  [&](gsheetpp::detail::HttpRequest const&) -> std::expected<gsheetpp::detail::HttpResponse, gsheetpp::GoogleSheetsError> {
                                                    transport_called = true;
                                                    return gsheetpp::detail::HttpResponse{};
                                                  }};
  auto const values           = std::vector<std::vector<std::string>>{{"demo"}};

  auto result = client.write_values_async("spreadsheet-id", "Sheet1!A1", values).get();

  REQUIRE_FALSE(result.has_value());
  CHECK(result.error().kind == gsheetpp::GoogleSheetsErrorKind::configuration);
  CHECK_FALSE(transport_called);
}

TEST_CASE("api key reads reject an empty key before issuing an HTTP request", "[client][api-key]") {
  auto transport_called = false;
  auto client           = gsheetpp::BasicGoogleSheetsClient<gsheetpp::ApiKeyAuth>{gsheetpp::ApiKeyAuth{},
                                                                                  [&](gsheetpp::detail::HttpRequest const&) -> std::expected<gsheetpp::detail::HttpResponse, gsheetpp::GoogleSheetsError> {
                                                                          transport_called = true;
                                                                          return gsheetpp::detail::HttpResponse{};
                                                                        }};

  auto result = client.read_values_async("spreadsheet-id", "Sheet1!A1:B2").get();

  REQUIRE_FALSE(result.has_value());
  CHECK(result.error().kind == gsheetpp::GoogleSheetsErrorKind::configuration);
  CHECK(result.error().message == "api_key is required");
  CHECK_FALSE(transport_called);
}

/**
 * @brief User OAuth2 の token 取得・更新・再試行挙動を検証します。
 */
TEST_CASE("user oauth authenticate_async exchanges an authorization code and persists refresh token", "[client][oauth]") {
  auto token_requests = 0;
  auto client =
      gsheetpp::BasicGoogleSheetsClient<gsheetpp::UserOAuth2Auth>{gsheetpp::UserOAuth2Auth{
                                                                      .client_id          = "client-id",
                                                                      .client_secret      = "client-secret",
                                                                      .redirect_uri       = "http://127.0.0.1/callback",
                                                                      .scopes             = {"https://www.googleapis.com/auth/spreadsheets"},
                                                                      .authorization_code = "auth-code-123",
                                                                  },
                                                                  [&](gsheetpp::detail::HttpRequest const& request) -> std::expected<gsheetpp::detail::HttpResponse, gsheetpp::GoogleSheetsError> {
                                                                    ++token_requests;
                                                                    CHECK(request.method == "POST");
                                                                    CHECK(request.url == "https://oauth2.googleapis.com/token");
                                                                    CHECK(request.body.find("grant_type=authorization_code") != std::string::npos);
                                                                    CHECK(request.body.find("code=auth-code-123") != std::string::npos);
                                                                    return gsheetpp::detail::HttpResponse{
                                                                        .status_code = 200,
                                                                        .body        = R"({"access_token":"oauth-token","token_type":"Bearer","expires_in":3600,"refresh_token":"refresh-123"})",
                                                                    };
                                                                  }};

  auto result = client.authenticate_async().get();

  REQUIRE(result.has_value());
  CHECK(result->access_token == "oauth-token");
  CHECK(client.authenticator().current_refresh_token() == "refresh-123");
  CHECK(token_requests == 1);
}

TEST_CASE("user oauth keeps the existing refresh token when response returns an empty one", "[client][oauth]") {
  auto client =
      gsheetpp::BasicGoogleSheetsClient<gsheetpp::UserOAuth2Auth>{gsheetpp::UserOAuth2Auth{
                                                                      .client_id     = "client-id",
                                                                      .client_secret = "client-secret",
                                                                      .refresh_token = "refresh-123",
                                                                  },
                                                                  [](gsheetpp::detail::HttpRequest const&) -> std::expected<gsheetpp::detail::HttpResponse, gsheetpp::GoogleSheetsError> {
                                                                    return gsheetpp::detail::HttpResponse{
                                                                        .status_code = 200,
                                                                        .body        = R"({"access_token":"oauth-token","token_type":"Bearer","expires_in":3600,"refresh_token":""})",
                                                                    };
                                                                  }};

  auto result = client.authenticate_async().get();

  REQUIRE(result.has_value());
  CHECK(client.authenticator().current_refresh_token() == "refresh-123");
}

TEST_CASE("user oauth prefers a refresh token over an authorization code", "[client][oauth]") {
  auto client =
      gsheetpp::BasicGoogleSheetsClient<gsheetpp::UserOAuth2Auth>{gsheetpp::UserOAuth2Auth{
                                                                      .client_id          = "client-id",
                                                                      .client_secret      = "client-secret",
                                                                      .redirect_uri       = "http://127.0.0.1/callback",
                                                                      .authorization_code = "stale-code",
                                                                      .refresh_token      = "refresh-123",
                                                                  },
                                                                  [](gsheetpp::detail::HttpRequest const& request) -> std::expected<gsheetpp::detail::HttpResponse, gsheetpp::GoogleSheetsError> {
                                                                    CHECK(request.body.find("grant_type=refresh_token") != std::string::npos);
                                                                    CHECK(request.body.find("refresh_token=refresh-123") != std::string::npos);
                                                                    CHECK(request.body.find("code=stale-code") == std::string::npos);
                                                                    return gsheetpp::detail::HttpResponse{
                                                                        .status_code = 200,
                                                                        .body        = R"({"access_token":"oauth-token","token_type":"Bearer","expires_in":3600})",
                                                                    };
                                                                  }};

  auto result = client.authenticate_async().get();

  REQUIRE(result.has_value());
  CHECK(result->access_token == "oauth-token");
}

TEST_CASE("user oauth clears the authorization code after a successful exchange", "[client][oauth]") {
  auto client = gsheetpp::BasicGoogleSheetsClient<gsheetpp::UserOAuth2Auth>{gsheetpp::UserOAuth2Auth{
                                                                                .client_id          = "client-id",
                                                                                .client_secret      = "client-secret",
                                                                                .redirect_uri       = "http://127.0.0.1/callback",
                                                                                .authorization_code = "auth-code-123",
                                                                            },
                                                                            [](gsheetpp::detail::HttpRequest const&) -> std::expected<gsheetpp::detail::HttpResponse, gsheetpp::GoogleSheetsError> {
                                                                              return gsheetpp::detail::HttpResponse{
                                                                                  .status_code = 200,
                                                                                  .body        = R"({"access_token":"oauth-token","token_type":"Bearer","expires_in":3600})",
                                                                              };
                                                                            }};

  auto result = client.authenticate_async().get();

  REQUIRE(result.has_value());
  CHECK(client.authenticator().authorization_code.empty());
}

TEST_CASE("user oauth requires either a refresh token or an authorization code", "[client][oauth]") {
  auto client = gsheetpp::BasicGoogleSheetsClient<gsheetpp::UserOAuth2Auth>{gsheetpp::UserOAuth2Auth{
                                                                                .client_id     = "client-id",
                                                                                .client_secret = "client-secret",
                                                                            },
                                                                            [](gsheetpp::detail::HttpRequest const&) -> std::expected<gsheetpp::detail::HttpResponse, gsheetpp::GoogleSheetsError> {
                                                                              FAIL("missing OAuth bootstrap data should fail before hitting the transport");
                                                                            }};

  auto result = client.authenticate_async().get();

  REQUIRE_FALSE(result.has_value());
  CHECK(result.error().kind == gsheetpp::GoogleSheetsErrorKind::authentication);
  CHECK(result.error().message == "user OAuth2 requires a refresh token or authorization code");
}

TEST_CASE("user oauth requires client_id", "[client][oauth]") {
  auto client = gsheetpp::BasicGoogleSheetsClient<gsheetpp::UserOAuth2Auth>{
      gsheetpp::UserOAuth2Auth{
          .client_secret = "client-secret",
          .refresh_token = "refresh-123",
      },
      [](gsheetpp::detail::HttpRequest const&) -> std::expected<gsheetpp::detail::HttpResponse, gsheetpp::GoogleSheetsError> { FAIL("missing client_id should fail before hitting the transport"); }};

  auto result = client.authenticate_async().get();

  REQUIRE_FALSE(result.has_value());
  CHECK(result.error().kind == gsheetpp::GoogleSheetsErrorKind::configuration);
  CHECK(result.error().message == "client_id is required");
}

TEST_CASE("user oauth requires client_secret", "[client][oauth]") {
  auto client = gsheetpp::BasicGoogleSheetsClient<gsheetpp::UserOAuth2Auth>{gsheetpp::UserOAuth2Auth{
                                                                                .client_id     = "client-id",
                                                                                .refresh_token = "refresh-123",
                                                                            },
                                                                            [](gsheetpp::detail::HttpRequest const&) -> std::expected<gsheetpp::detail::HttpResponse, gsheetpp::GoogleSheetsError> {
                                                                              FAIL("missing client_secret should fail before hitting the transport");
                                                                            }};

  auto result = client.authenticate_async().get();

  REQUIRE_FALSE(result.has_value());
  CHECK(result.error().kind == gsheetpp::GoogleSheetsErrorKind::configuration);
  CHECK(result.error().message == "client_secret is required");
}

TEST_CASE("user oauth authorization_code exchange requires redirect_uri", "[client][oauth]") {
  auto client = gsheetpp::BasicGoogleSheetsClient<gsheetpp::UserOAuth2Auth>{gsheetpp::UserOAuth2Auth{
                                                                                .client_id          = "client-id",
                                                                                .client_secret      = "client-secret",
                                                                                .authorization_code = "auth-code-123",
                                                                            },
                                                                            [](gsheetpp::detail::HttpRequest const&) -> std::expected<gsheetpp::detail::HttpResponse, gsheetpp::GoogleSheetsError> {
                                                                              FAIL("missing redirect_uri should fail before hitting the transport");
                                                                            }};

  auto result = client.authenticate_async().get();

  REQUIRE_FALSE(result.has_value());
  CHECK(result.error().kind == gsheetpp::GoogleSheetsErrorKind::configuration);
  CHECK(result.error().message == "redirect_uri is required for authorization_code exchange");
}

TEST_CASE("moved-from user oauth objects keep refresh token accessors safe", "[client][oauth]") {
  auto auth = gsheetpp::UserOAuth2Auth{
      .client_id          = "client-id",
      .client_secret      = "client-secret",
      .authorization_code = "auth-code-123",
      .refresh_token      = "refresh-123",
  };
  auto moved = std::move(auth);

  CHECK_NOTHROW(std::ignore = auth.current_refresh_token());
  CHECK_NOTHROW(auth.set_refresh_token("replacement"));
  auth.authorization_code = "auth-code-456";
  CHECK(auth.current_authorization_code() == "auth-code-456");
  CHECK_NOTHROW(auth.clear_authorization_code());
  CHECK(auth.current_authorization_code().empty());
  CHECK(moved.current_refresh_token() == "refresh-123");
}

TEST_CASE("moved-from user oauth accessors are safe from multiple threads", "[client][oauth]") {
  auto auth = gsheetpp::UserOAuth2Auth{
      .client_id     = "client-id",
      .client_secret = "client-secret",
      .refresh_token = "refresh-123",
  };
  auto moved = std::move(auth);

  auto threads = std::vector<std::thread>{};
  for (int i = 0; i < 4; ++i) {
    threads.emplace_back([&auth] {
      for (int j = 0; j < 100; ++j) {
        std::ignore = auth.current_refresh_token();
        auth.set_refresh_token("replacement");
        std::ignore = auth.current_authorization_code();
        auth.clear_authorization_code();
      }
    });
  }
  for (auto& thread : threads) {
    thread.join();
  }

  CHECK(moved.current_refresh_token() == "refresh-123");
}

TEST_CASE("user oauth retries once after a 401 response", "[client][oauth]") {
  auto token_requests = 0;
  auto read_requests  = 0;
  auto client =
      gsheetpp::BasicGoogleSheetsClient<gsheetpp::UserOAuth2Auth>{gsheetpp::UserOAuth2Auth{
                                                                      .client_id          = "client-id",
                                                                      .client_secret      = "client-secret",
                                                                      .redirect_uri       = "http://127.0.0.1/callback",
                                                                      .authorization_code = "auth-code-123",
                                                                  },
                                                                  [&](gsheetpp::detail::HttpRequest const& request) -> std::expected<gsheetpp::detail::HttpResponse, gsheetpp::GoogleSheetsError> {
                                                                    if (request.url == "https://oauth2.googleapis.com/token") {
                                                                      ++token_requests;
                                                                      if (token_requests == 1) {
                                                                        return gsheetpp::detail::HttpResponse{
                                                                            .status_code = 200,
                                                                            .body        = R"({"access_token":"oauth-token-1","token_type":"Bearer","expires_in":3600,"refresh_token":"refresh-123"})",
                                                                        };
                                                                      }

                                                                      CHECK(request.body.find("grant_type=refresh_token") != std::string::npos);
                                                                      return gsheetpp::detail::HttpResponse{
                                                                          .status_code = 200,
                                                                          .body        = R"({"access_token":"oauth-token-2","token_type":"Bearer","expires_in":3600})",
                                                                      };
                                                                    }

                                                                    ++read_requests;
                                                                    if (read_requests == 1) {
                                                                      CHECK(request.headers.at(0) == "Authorization: Bearer oauth-token-1");
                                                                      return gsheetpp::detail::HttpResponse{
                                                                          .status_code = 401,
                                                                          .body        = R"({"error":{"code":401,"message":"expired","status":"UNAUTHENTICATED"}})",
                                                                      };
                                                                    }

                                                                    CHECK(request.headers.at(0) == "Authorization: Bearer oauth-token-2");
                                                                    return gsheetpp::detail::HttpResponse{
                                                                        .status_code = 200,
                                                                        .body        = R"({"range":"Sheet1!A1:B2","majorDimension":"ROWS","values":[["ok"]]})",
                                                                    };
                                                                  }};

  auto result = client.read_values_async("spreadsheet-id", "Sheet1!A1:B2").get();

  REQUIRE(result.has_value());
  CHECK(token_requests == 2);
  CHECK(read_requests == 2);
  CHECK(result->values.at(0).at(0) == "ok");
}

TEST_CASE("user oauth returns the post-retry error after a second 401 response", "[client][oauth]") {
  auto token_requests = 0;
  auto read_requests  = 0;
  auto client =
      gsheetpp::BasicGoogleSheetsClient<gsheetpp::UserOAuth2Auth>{gsheetpp::UserOAuth2Auth{
                                                                      .client_id          = "client-id",
                                                                      .client_secret      = "client-secret",
                                                                      .redirect_uri       = "http://127.0.0.1/callback",
                                                                      .authorization_code = "auth-code-123",
                                                                  },
                                                                  [&](gsheetpp::detail::HttpRequest const& request) -> std::expected<gsheetpp::detail::HttpResponse, gsheetpp::GoogleSheetsError> {
                                                                    if (request.url == "https://oauth2.googleapis.com/token") {
                                                                      ++token_requests;
                                                                      if (token_requests == 1) {
                                                                        return gsheetpp::detail::HttpResponse{
                                                                            .status_code = 200,
                                                                            .body        = R"({"access_token":"oauth-token-1","token_type":"Bearer","expires_in":3600,"refresh_token":"refresh-123"})",
                                                                        };
                                                                      }

                                                                      return gsheetpp::detail::HttpResponse{
                                                                          .status_code = 200,
                                                                          .body        = R"({"access_token":"oauth-token-2","token_type":"Bearer","expires_in":3600})",
                                                                      };
                                                                    }

                                                                    ++read_requests;
                                                                    if (read_requests == 1) {
                                                                      return gsheetpp::detail::HttpResponse{
                                                                          .status_code = 401,
                                                                          .body        = R"({"error":{"code":401,"message":"expired","status":"UNAUTHENTICATED"}})",
                                                                      };
                                                                    }

                                                                    return gsheetpp::detail::HttpResponse{
                                                                        .status_code = 401,
                                                                        .body        = R"({"error":{"code":401,"message":"still expired","status":"UNAUTHENTICATED"}})",
                                                                    };
                                                                  }};

  auto result = client.read_values_async("spreadsheet-id", "Sheet1!A1:B2").get();

  REQUIRE_FALSE(result.has_value());
  CHECK(token_requests == 2);
  CHECK(read_requests == 2);
  CHECK(result.error().kind == gsheetpp::GoogleSheetsErrorKind::api_response);
  CHECK(result.error().message == "still expired");
}

TEST_CASE("concurrent oauth retries share one refresh after 401", "[client][oauth]") {
  auto token_requests              = std::atomic_int{0};
  auto read_requests               = std::atomic_int{0};
  auto first_wave_mutex            = std::mutex{};
  auto first_wave_cv               = std::condition_variable{};
  auto first_wave_token_1_requests = 0;
  auto client =
      gsheetpp::BasicGoogleSheetsClient<gsheetpp::UserOAuth2Auth>{gsheetpp::UserOAuth2Auth{
                                                                      .client_id     = "client-id",
                                                                      .client_secret = "client-secret",
                                                                      .refresh_token = "refresh-123",
                                                                  },
                                                                  [&](gsheetpp::detail::HttpRequest const& request) -> std::expected<gsheetpp::detail::HttpResponse, gsheetpp::GoogleSheetsError> {
                                                                    if (request.url == "https://oauth2.googleapis.com/token") {
                                                                      ++token_requests;
                                                                      if (token_requests == 1) {
                                                                        return gsheetpp::detail::HttpResponse{
                                                                            .status_code = 200,
                                                                            .body        = R"({"access_token":"oauth-token-1","token_type":"Bearer","expires_in":3600})",
                                                                        };
                                                                      }

                                                                      return gsheetpp::detail::HttpResponse{
                                                                          .status_code = 200,
                                                                          .body        = R"({"access_token":"oauth-token-2","token_type":"Bearer","expires_in":3600})",
                                                                      };
                                                                    }

                                                                    ++read_requests;
                                                                    if (request.headers.at(0) == "Authorization: Bearer oauth-token-1") {
                                                                      // 2 本のリクエストが同じ失効トークンで 401 を受ける状況を同期的に再現します。
                                                                      auto lock = std::unique_lock{first_wave_mutex};
                                                                      ++first_wave_token_1_requests;
                                                                      if (first_wave_token_1_requests < 2) {
                                                                        first_wave_cv.wait(lock, [&] { return first_wave_token_1_requests == 2; });
                                                                      } else {
                                                                        first_wave_cv.notify_all();
                                                                      }
                                                                      return gsheetpp::detail::HttpResponse{
                                                                          .status_code = 401,
                                                                          .body        = R"({"error":{"code":401,"message":"expired","status":"UNAUTHENTICATED"}})",
                                                                      };
                                                                    }

                                                                    CHECK(request.headers.at(0) == "Authorization: Bearer oauth-token-2");
                                                                    return gsheetpp::detail::HttpResponse{
                                                                        .status_code = 200,
                                                                        .body        = R"({"range":"Sheet1!A1:B2","majorDimension":"ROWS","values":[["ok"]]})",
                                                                    };
                                                                  }};

  auto       future_a = client.read_values_async("spreadsheet-id", "Sheet1!A1:B2");
  auto       future_b = client.read_values_async("spreadsheet-id", "Sheet1!A1:B2");
  auto const result_a = future_a.get();
  auto const result_b = future_b.get();

  REQUIRE(result_a.has_value());
  REQUIRE(result_b.has_value());
  CHECK(token_requests == 2);
  CHECK(read_requests == 4);
}

TEST_CASE("service account retries once after a 401 response", "[client][service-account]") {
  auto token_requests = 0;
  auto read_requests  = 0;
  auto client         = gsheetpp::detail::make_google_sheets_client_for_test(
      gsheetpp::ServiceAccountConfig{
                  .client_email = "svc@example.iam.gserviceaccount.com",
                  .private_key  = make_test_private_key(),
                  .token_uri    = "https://oauth2.googleapis.com/token",
                  .project_id   = "demo-project",
      },
      [&](gsheetpp::detail::HttpRequest const& request) -> std::expected<gsheetpp::detail::HttpResponse, gsheetpp::GoogleSheetsError> {
        if (request.url == "https://oauth2.googleapis.com/token") {
          ++token_requests;
          return gsheetpp::detail::HttpResponse{
              .status_code = 200,
              .body        = std::format(R"({{"access_token":"token-value-{}","token_type":"Bearer","expires_in":3600}})", token_requests),
          };
        }

        ++read_requests;
        if (read_requests == 1) {
          return gsheetpp::detail::HttpResponse{
              .status_code = 401,
              .body        = R"({"error":{"code":401,"message":"expired","status":"UNAUTHENTICATED"}})",
          };
        }
        CHECK(request.headers.at(0) == "Authorization: Bearer token-value-2");
        return gsheetpp::detail::HttpResponse{
            .status_code = 200,
            .body        = R"({"range":"Sheet1!A1:B2","majorDimension":"ROWS","values":[["ok"]]})",
        };
      });

  auto result = client.read_values_async("spreadsheet-id", "Sheet1!A1:B2").get();

  REQUIRE(result.has_value());
  CHECK(token_requests == 2);
  CHECK(read_requests == 2);
}

TEST_CASE("service account discards a stale token when refresh fails", "[client][service-account]") {
  auto token_requests = 0;
  auto read_requests  = 0;
  auto client         = gsheetpp::detail::make_google_sheets_client_for_test(
      gsheetpp::ServiceAccountConfig{
                  .client_email = "svc@example.iam.gserviceaccount.com",
                  .private_key  = make_test_private_key(),
                  .token_uri    = "https://oauth2.googleapis.com/token",
                  .project_id   = "demo-project",
      },
      [&](gsheetpp::detail::HttpRequest const& request) -> std::expected<gsheetpp::detail::HttpResponse, gsheetpp::GoogleSheetsError> {
        if (request.url == "https://oauth2.googleapis.com/token") {
          ++token_requests;
          if (token_requests == 2) {
            return gsheetpp::detail::HttpResponse{
                .status_code = 503,
                .body        = R"({"error":"temporarily unavailable"})",
            };
          }
          return gsheetpp::detail::HttpResponse{
              .status_code = 200,
              .body        = std::format(R"({{"access_token":"token-value-{}","token_type":"Bearer","expires_in":3600}})", token_requests),
          };
        }

        ++read_requests;
        if (read_requests == 1) {
          return gsheetpp::detail::HttpResponse{
              .status_code = 401,
              .body        = R"({"error":{"code":401,"message":"expired","status":"UNAUTHENTICATED"}})",
          };
        }
        CHECK(request.headers.at(0) == "Authorization: Bearer token-value-3");
        return gsheetpp::detail::HttpResponse{
            .status_code = 200,
            .body        = R"({"range":"Sheet1!A1:B2","majorDimension":"ROWS","values":[["ok"]]})",
        };
      });

  auto failed = client.read_values_async("spreadsheet-id", "Sheet1!A1:B2").get();
  REQUIRE_FALSE(failed.has_value());
  CHECK(token_requests == 2);
  CHECK(read_requests == 1);

  auto retried = client.read_values_async("spreadsheet-id", "Sheet1!A1:B2").get();
  REQUIRE(retried.has_value());
  CHECK(token_requests == 3);
  CHECK(read_requests == 2);
}

TEST_CASE("service account retries at most once after repeated 401 responses", "[client][service-account]") {
  auto token_requests = 0;
  auto read_requests  = 0;
  auto client         = gsheetpp::detail::make_google_sheets_client_for_test(
      gsheetpp::ServiceAccountConfig{
                  .client_email = "svc@example.iam.gserviceaccount.com",
                  .private_key  = make_test_private_key(),
                  .token_uri    = "https://oauth2.googleapis.com/token",
                  .project_id   = "demo-project",
      },
      [&](gsheetpp::detail::HttpRequest const& request) -> std::expected<gsheetpp::detail::HttpResponse, gsheetpp::GoogleSheetsError> {
        if (request.url == "https://oauth2.googleapis.com/token") {
          ++token_requests;
          return gsheetpp::detail::HttpResponse{
              .status_code = 200,
              .body        = R"({"access_token":"token-value","token_type":"Bearer","expires_in":3600})",
          };
        }

        ++read_requests;
        return gsheetpp::detail::HttpResponse{
            .status_code = 401,
            .body        = R"({"error":{"code":401,"message":"still expired","status":"UNAUTHENTICATED"}})",
        };
      });

  auto result = client.read_values_async("spreadsheet-id", "Sheet1!A1:B2").get();

  REQUIRE_FALSE(result.has_value());
  CHECK(token_requests == 2);
  CHECK(read_requests == 2);
  CHECK(result.error().kind == gsheetpp::GoogleSheetsErrorKind::api_response);
  CHECK(result.error().message == "still expired");
}

TEST_CASE("get_used_range_async quotes sheet names for A1 notation", "[client]") {
  auto seen_urls = std::vector<std::string>{};
  auto client    = gsheetpp::BasicGoogleSheetsClient{
      gsheetpp::ApiKeyAuth{.api_key = "demo-key"},
      [&](gsheetpp::detail::HttpRequest const& request) -> std::expected<gsheetpp::detail::HttpResponse, gsheetpp::GoogleSheetsError> {
        seen_urls.push_back(request.url);
        return gsheetpp::detail::HttpResponse{
            .status_code = 200,
            .body        = R"({"range":"'Sheet'!A1:B2","majorDimension":"ROWS","values":[]})",
        };
      }};

  auto const first = client.get_used_range_async("spreadsheet-id", "Bob's Sheet").get();
  REQUIRE(first.has_value());
  REQUIRE(seen_urls.size() == 1);
  CHECK(seen_urls[0].find("/values/%27Bob%27%27s%20Sheet%27?key=demo-key") != std::string::npos);

  auto const second = client.get_used_range_async("spreadsheet-id", "A1").get();
  REQUIRE(second.has_value());
  REQUIRE(seen_urls.size() == 2);
  CHECK(seen_urls[1].find("/values/%27A1%27?key=demo-key") != std::string::npos);
}

TEST_CASE("merge_cells_async builds correct batchUpdate request", "[client]") {
  auto const config = gsheetpp::ServiceAccountConfig{
      .client_email = "svc@example.iam.gserviceaccount.com",
      .private_key  = make_test_private_key(),
      .token_uri    = "https://oauth2.googleapis.com/token",
  };

  auto client =
      gsheetpp::detail::make_google_sheets_client_for_test(config, [](gsheetpp::detail::HttpRequest const& request) -> std::expected<gsheetpp::detail::HttpResponse, gsheetpp::GoogleSheetsError> {
        if (request.url == "https://oauth2.googleapis.com/token") {
          return gsheetpp::detail::HttpResponse{
              .status_code = 200,
              .body        = R"({"access_token":"token-value","token_type":"Bearer","expires_in":3600})",
          };
        }

        CHECK(request.method == "POST");
        CHECK(request.url.find(":batchUpdate") != std::string::npos);
        CHECK(request.body.find("\"mergeCells\"") != std::string::npos);
        CHECK(request.body.find("\"mergeType\":\"MERGE_ROWS\"") != std::string::npos);
        CHECK(request.body.find("\"sheetId\":123") != std::string::npos);
        return gsheetpp::detail::HttpResponse{.status_code = 200, .body = "{}"};
      });

  auto const range = gsheetpp::GridRange{.sheet_id = 123, .start_row = 0, .end_row = 2};
  auto       result = client.merge_cells_async("spreadsheet-id", range, gsheetpp::MergeType::merge_rows).get();

  REQUIRE(result.has_value());
}

TEST_CASE("unmerge_cells_async builds correct batchUpdate request", "[client]") {
  auto const config = gsheetpp::ServiceAccountConfig{
      .client_email = "svc@example.iam.gserviceaccount.com",
      .private_key  = make_test_private_key(),
      .token_uri    = "https://oauth2.googleapis.com/token",
  };

  auto client =
      gsheetpp::detail::make_google_sheets_client_for_test(config, [](gsheetpp::detail::HttpRequest const& request) -> std::expected<gsheetpp::detail::HttpResponse, gsheetpp::GoogleSheetsError> {
        if (request.url == "https://oauth2.googleapis.com/token") {
          return gsheetpp::detail::HttpResponse{
              .status_code = 200,
              .body        = R"({"access_token":"token-value","token_type":"Bearer","expires_in":3600})",
          };
        }

        CHECK(request.method == "POST");
        CHECK(request.url.find(":batchUpdate") != std::string::npos);
        CHECK(request.body.find("\"unmergeCells\"") != std::string::npos);
        CHECK(request.body.find("\"sheetId\":456") != std::string::npos);
        return gsheetpp::detail::HttpResponse{.status_code = 200, .body = "{}"};
      });

  auto const range = gsheetpp::GridRange{.sheet_id = 456, .start_row = 1, .end_row = 5};
  auto       result = client.unmerge_cells_async("spreadsheet-id", range).get();

  REQUIRE(result.has_value());
}
