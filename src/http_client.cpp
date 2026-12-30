#include "http_client.hpp"

#include <curl/curl.h>

#include <cstdint>
#include <tuple>

/**
 * @file http_client.cpp
 * @brief libcurl を使って detail::HttpRequest を送信する実装です。
 *
 * 設計ノート:
 *   - libcurl の curl_easy_* 関数群はハンドル単位で非スレッドセーフです。
 *     そのため本実装ではスレッドローカルの easy handle を `curl_easy_reset()` で
 *     再利用し、Keep-Alive / TLS セッションなどの接続キャッシュを維持します。
 *     スレッドをまたいでハンドルを共有しないため race も起こしません。
 *   - ボディは CURLOPT_COPYPOSTFIELDS を使って libcurl 側に複製させています。
 *     これによりリクエスト送信が完了するまで呼び出し側の body 文字列を
 *     生存させておく必要がなく、401 retry 時のように元の body 文字列を
 *     別用途に move してしまっても安全に再送できます。
 */

namespace gsheetpp::http {

namespace {

  /**
   * @brief libcurl の書き込みコールバックです。
   * @param ptr libcurl が渡す受信データ先頭です。
   * @param size 要素サイズです。
   * @param nmemb 要素数です。
   * @param userdata std::string として解釈する蓄積先です。
   * @return 消費したバイト数です。
   */
  auto write_callback(char* ptr, size_t size, size_t nmemb, void* userdata) -> size_t {
    auto const total  = size * nmemb;
    auto*      buffer = static_cast<std::string*>(userdata);
    try {
      buffer->append(ptr, total);
    } catch (...) {
      return 0;
    }
    return total;
  }

  /**
   * @brief libcurl のグローバル初期化を 1 回だけ実行します。
   * @return 初期化に成功した場合 true です。
   */
  auto ensure_curl_initialized() -> bool {
    // curl_global_cleanup() は他スレッドや静的オブジェクトが libcurl を使用中に呼ぶと
    // 危険なため、atexit 登録せずプロセス終了時の OS 解放に委ねます。
    static auto const result = curl_global_init(CURL_GLOBAL_DEFAULT);
    return result == CURLE_OK;
  }

  /**
   * @brief スレッドごとに再利用する libcurl easy handle を RAII で管理します。
   */
  class ThreadLocalCurlHandle {
public:
    ThreadLocalCurlHandle() = default;

    ThreadLocalCurlHandle(ThreadLocalCurlHandle const&)                    = delete;
    auto operator=(ThreadLocalCurlHandle const&) -> ThreadLocalCurlHandle& = delete;
    ThreadLocalCurlHandle(ThreadLocalCurlHandle&&)                         = delete;
    auto operator=(ThreadLocalCurlHandle&&) -> ThreadLocalCurlHandle&      = delete;

    ~ThreadLocalCurlHandle() {
      if (curl_ != nullptr) {
        curl_easy_cleanup(curl_);
      }
    }

    auto get() -> CURL* {
      if (curl_ == nullptr) {
        curl_ = curl_easy_init();
      }
      return curl_;
    }

    auto reset() -> void {
      if (curl_ != nullptr) {
        curl_easy_reset(curl_);
      }
    }

private:
    CURL* curl_{nullptr};
  };

  /**
   * @brief 現在スレッドの easy handle を返します。
   * @return スレッドローカルな libcurl easy handle です。
   */
  auto current_thread_curl_handle() -> ThreadLocalCurlHandle& {
    thread_local auto handle = ThreadLocalCurlHandle{};
    return handle;
  }

  /**
   * @brief 関数終了時に easy handle のリクエスト固有設定をリセットします。
   */
  class HandleResetGuard {
public:
    explicit HandleResetGuard(ThreadLocalCurlHandle& handle) : handle_{handle} {}
    ~HandleResetGuard() { handle_.reset(); }

    HandleResetGuard(HandleResetGuard const&)                    = delete;
    auto operator=(HandleResetGuard const&) -> HandleResetGuard& = delete;
    HandleResetGuard(HandleResetGuard&&)                         = delete;
    auto operator=(HandleResetGuard&&) -> HandleResetGuard&      = delete;

private:
    ThreadLocalCurlHandle& handle_;
  };

  /**
   * @brief 1 回のリクエスト用のヘッダーリストを RAII で管理します。
   */
  class HeaderList {
public:
    HeaderList() = default;

    HeaderList(HeaderList const&)                    = delete;
    auto operator=(HeaderList const&) -> HeaderList& = delete;
    HeaderList(HeaderList&&)                         = delete;
    auto operator=(HeaderList&&) -> HeaderList&      = delete;

    ~HeaderList() {
      if (headers_ != nullptr) {
        curl_slist_free_all(headers_);
      }
    }

    auto append(char const* header_line) -> bool {
      auto* updated = curl_slist_append(headers_, header_line);
      if (updated == nullptr) {
        return false;
      }
      headers_ = updated;
      return true;
    }

    auto get() -> curl_slist* { return headers_; }

private:
    curl_slist* headers_{nullptr};
  };

}  // namespace

/**
 * @brief 単一の HTTP リクエストを libcurl で実行します。
 * @param request 実行する HTTP リクエストです。
 * @return 成功時は HttpResponse、失敗時は GoogleSheetsError です。
 */
auto perform_http_request(detail::HttpRequest const& request) -> std::expected<detail::HttpResponse, GoogleSheetsError> {
  if (!ensure_curl_initialized()) {
    return std::unexpected{GoogleSheetsError{
        .kind    = GoogleSheetsErrorKind::network,
        .message = "failed to initialize curl",
    }};
  }

  auto& handle = current_thread_curl_handle();
  auto* curl   = handle.get();
  if (curl == nullptr) {
    return std::unexpected{GoogleSheetsError{
        .kind    = GoogleSheetsErrorKind::network,
        .message = "failed to initialize curl",
    }};
  }
  handle.reset();
  auto const reset_guard = HandleResetGuard{handle};

  auto response = detail::HttpResponse{};

  // 呼び出し側が組み立てたヘッダー列を、そのまま libcurl の slist に移します。
  auto headers = HeaderList{};
  for (auto const& header : request.headers) {
    if (!headers.append(header.c_str())) {
      return std::unexpected{GoogleSheetsError{
          .kind    = GoogleSheetsErrorKind::network,
          .message = "failed to append request header",
      }};
    }
  }

  auto constexpr CONNECT_TIMEOUT_SECONDS = 10L;
  auto constexpr TOTAL_TIMEOUT_SECONDS   = 30L;

  curl_easy_setopt(curl, CURLOPT_URL, request.url.c_str());
  curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, CONNECT_TIMEOUT_SECONDS);
  curl_easy_setopt(curl, CURLOPT_TIMEOUT, TOTAL_TIMEOUT_SECONDS);
  curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers.get());
  curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_callback);
  curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response.body);
  curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);

  if (request.method == "POST") {
    curl_easy_setopt(curl, CURLOPT_POST, 1L);
  } else if (request.method != "GET") {
    curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, request.method.c_str());
  }

  if (!request.body.empty()) {
    // COPYPOSTFIELDS を使うことで、libcurl が必要なサイズを確定する前に
    // 呼び出し側 body 文字列が破棄されても安全です。
    curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE_LARGE, static_cast<curl_off_t>(request.body.size()));
    curl_easy_setopt(curl, CURLOPT_COPYPOSTFIELDS, request.body.data());
  }

  // 通信エラーと HTTP エラーステータスは分けて扱いたいため、
  // ここでは curl 自体の失敗だけを network として返します。
  auto const result = curl_easy_perform(curl);
  if (result != CURLE_OK) {
    auto const error = GoogleSheetsError{
        .kind    = GoogleSheetsErrorKind::network,
        .message = curl_easy_strerror(result),
    };
    return std::unexpected{error};
  }

  auto response_code = long{};
  std::ignore        = curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &response_code);
  response.status_code = static_cast<std::int64_t>(response_code);
  return response;
}

}  // namespace gsheetpp::http
