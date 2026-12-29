find_package(Catch2 REQUIRED CONFIG)

file(GLOB test_src CONFIGURE_DEPENDS test_*.cpp)

add_executable(all_test ${test_src})
target_link_libraries(all_test PRIVATE Catch2::Catch2WithMain gsheetpp jwt-cpp::jwt-cpp nlohmann_json::nlohmann_json)
target_include_directories(all_test
  PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/..
    ${CMAKE_CURRENT_SOURCE_DIR}/../src
)
target_compile_features(all_test PRIVATE cxx_std_23)
target_compile_options(all_test PRIVATE ${GSHEETPP_WARNINGS})
target_compile_definitions(all_test PRIVATE ${GSHEETPP_COMPILE_DEFINITIONS})
target_link_options(all_test PRIVATE ${GSHEETPP_STATIC_LINK_OPTIONS})

add_test(NAME all_test COMMAND all_test -r junit)
