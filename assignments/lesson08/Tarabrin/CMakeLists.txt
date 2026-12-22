cmake_minimum_required(VERSION 3.15)
project(FLESH_CARDS LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(nlohmann_json 3.11 REQUIRED)
find_package(CURL REQUIRED)

add_library(core_lib STATIC
    src/config.cpp
    src/file_reader.cpp
    src/http_client.cpp
    src/request_construct.cpp
    src/source_check.cpp
    src/text_utils.cpp
    src/schedule.cpp
)

target_include_directories(core_lib PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(core_lib PUBLIC nlohmann_json::nlohmann_json)
target_link_libraries(core_lib PUBLIC CURL::libcurl)

add_executable(app examples/main.cpp)

target_link_libraries(app PRIVATE core_lib)

enable_testing()

add_executable(unit_tests tests/unit_tests.cpp)
target_link_libraries(unit_tests PRIVATE core_lib)
target_compile_definitions(unit_tests PRIVATE PROJECT_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
add_test(NAME unit_tests COMMAND unit_tests)

add_executable(control_tests tests/control_tests.cpp)
target_link_libraries(control_tests PRIVATE core_lib)
target_compile_definitions(control_tests PRIVATE PROJECT_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
add_test(NAME control_tests COMMAND control_tests)

add_executable(bench_generate tests/bench_generate.cpp)
target_link_libraries(bench_generate PRIVATE core_lib)
target_compile_definitions(bench_generate PRIVATE PROJECT_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")