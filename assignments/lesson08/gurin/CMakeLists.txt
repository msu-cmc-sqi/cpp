cmake_minimum_required(VERSION 3.16)
project(cpp_explain LANGUAGES CXX)

if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()

find_package(nlohmann_json 3.11.3 EXACT QUIET)
if(NOT nlohmann_json_FOUND)
    include(FetchContent)
    set(JSON_ARCHIVE "https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz")
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/build/downloads/json-3.11.3.tar.xz")
        set(JSON_ARCHIVE "${CMAKE_CURRENT_SOURCE_DIR}/build/downloads/json-3.11.3.tar.xz")
    endif()
    FetchContent_Declare(nlohmann_json
        URL "${JSON_ARCHIVE}"
        URL_HASH SHA256=d6c65aca6b1ed68e7a182f4757257b107ae403032760ed6ef121c9d55e81757d)
    FetchContent_MakeAvailable(nlohmann_json)
endif()

add_library(diagnostics src/diagnostics.cpp)
target_include_directories(diagnostics PUBLIC src)
target_compile_features(diagnostics PUBLIC cxx_std_17)
set_target_properties(diagnostics PROPERTIES CXX_EXTENSIONS OFF)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(diagnostics PRIVATE -Wall -Wextra -Wpedantic)
endif()

find_package(CURL REQUIRED)
add_executable(cpp-explain src/main.cpp src/context.cpp src/model.cpp src/report.cpp)
target_link_libraries(cpp-explain PRIVATE diagnostics CURL::libcurl nlohmann_json::nlohmann_json)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(cpp-explain PRIVATE -Wall -Wextra -Wpedantic)
endif()

include(CTest)
if(BUILD_TESTING)
    add_executable(diagnostics_tests tests/diagnostics_tests.cpp)
    target_link_libraries(diagnostics_tests PRIVATE diagnostics)
    add_test(NAME diagnostics COMMAND diagnostics_tests)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_test(NAME cli COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_tests.py"
        $<TARGET_FILE:cpp-explain>)
    add_test(NAME integration COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/integration.py"
        $<TARGET_FILE:cpp-explain>)
    set_tests_properties(cli integration PROPERTIES TIMEOUT 60)
endif()
