cmake_minimum_required(VERSION 3.25)
project(gsheetpp
  VERSION 0.1.0
  LANGUAGES CXX
)

option(BUILD_TEST "Build tests" ON)
option(BUILD_EXAMPLE "Build examples" ON)

set(GSHEETPP_WARNINGS)
set(GSHEETPP_COMPILE_DEFINITIONS)
if (MSVC)
  set(GSHEETPP_WARNINGS /W4)
  set(GSHEETPP_COMPILE_DEFINITIONS NOMINMAX)
elseif (CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  set(GSHEETPP_WARNINGS -Wall -Wextra -pedantic)
endif ()

option(STATIC "static binary" OFF)
set(GSHEETPP_STATIC_LINK_OPTIONS)
if (CMAKE_COMPILER_IS_GNUCXX AND STATIC)
  set(GSHEETPP_STATIC_LINK_OPTIONS -static -static-libstdc++ -static-libgcc)
endif ()

set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(CURL REQUIRED)
find_package(OpenSSL REQUIRED)
find_package(glaze CONFIG REQUIRED)
find_package(jwt-cpp CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)

add_library(gsheetpp)
add_library(gsheetpp::gsheetpp ALIAS gsheetpp)
target_sources(gsheetpp
  PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src/google_sheets_client.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/http_client.cpp
)
target_compile_features(gsheetpp PUBLIC cxx_std_23)
target_compile_options(gsheetpp PRIVATE ${GSHEETPP_WARNINGS})
target_compile_definitions(gsheetpp PRIVATE ${GSHEETPP_COMPILE_DEFINITIONS})
target_include_directories(gsheetpp
  PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
  PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(gsheetpp
  PRIVATE
    CURL::libcurl
    OpenSSL::SSL
    OpenSSL::Crypto
    glaze::glaze
    jwt-cpp::jwt-cpp
    nlohmann_json::nlohmann_json
)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

install(TARGETS gsheetpp
  EXPORT gsheetppTargets
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
  INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

install(DIRECTORY include/
  DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

install(EXPORT gsheetppTargets
  FILE gsheetppTargets.cmake
  NAMESPACE gsheetpp::
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/gsheetpp
)

configure_package_config_file(
  ${CMAKE_CURRENT_SOURCE_DIR}/cmake/gsheetppConfig.cmake.in
  ${CMAKE_CURRENT_BINARY_DIR}/gsheetppConfig.cmake
  INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/gsheetpp
)

write_basic_package_version_file(
  ${CMAKE_CURRENT_BINARY_DIR}/gsheetppConfigVersion.cmake
  VERSION ${PROJECT_VERSION}
  COMPATIBILITY SameMajorVersion
)

install(FILES
  ${CMAKE_CURRENT_BINARY_DIR}/gsheetppConfig.cmake
  ${CMAKE_CURRENT_BINARY_DIR}/gsheetppConfigVersion.cmake
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/gsheetpp
)

if(BUILD_EXAMPLE)
  add_executable(gsheetpp_example ${CMAKE_CURRENT_SOURCE_DIR}/examples/main.cpp)
  target_link_libraries(gsheetpp_example PRIVATE gsheetpp glaze::glaze)
  target_compile_features(gsheetpp_example PRIVATE cxx_std_23)
  target_compile_options(gsheetpp_example PRIVATE ${GSHEETPP_WARNINGS})
  target_compile_definitions(gsheetpp_example PRIVATE ${GSHEETPP_COMPILE_DEFINITIONS})
  target_link_options(gsheetpp_example PRIVATE ${GSHEETPP_STATIC_LINK_OPTIONS})

  add_executable(gsheetpp_oauth_sample ${CMAKE_CURRENT_SOURCE_DIR}/examples/oauth_sample.cpp)
  target_link_libraries(gsheetpp_oauth_sample PRIVATE gsheetpp glaze::glaze)
  target_compile_features(gsheetpp_oauth_sample PRIVATE cxx_std_23)
  target_compile_options(gsheetpp_oauth_sample PRIVATE ${GSHEETPP_WARNINGS})
  target_compile_definitions(gsheetpp_oauth_sample PRIVATE ${GSHEETPP_COMPILE_DEFINITIONS})
  target_link_options(gsheetpp_oauth_sample PRIVATE ${GSHEETPP_STATIC_LINK_OPTIONS})
endif()

if(BUILD_TEST)
  enable_testing()
  add_subdirectory(test)
endif()
