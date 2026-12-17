cmake_minimum_required(VERSION 3.16)
project(blackbox_analyzer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)

set(GH_HOST "github.com")
FetchContent_Declare(
    json
    URL "https://${GH_HOST}/nlohmann/json/releases/download/v3.11.3/json.tar.xz"
)
FetchContent_Declare(
    httplib
    URL "https://${GH_HOST}/yhirose/cpp-httplib/archive/refs/tags/v0.18.3.tar.gz"
)
FetchContent_MakeAvailable(json httplib)

add_library(blackbox_core
    src/LogParser.cpp
    src/LlmClient.cpp
    src/ReportBuilder.cpp
)
target_include_directories(blackbox_core PUBLIC include)
target_link_libraries(blackbox_core PUBLIC nlohmann_json::nlohmann_json httplib::httplib pthread)

add_executable(blackbox src/main.cpp)
target_link_libraries(blackbox PRIVATE blackbox_core)

enable_testing()
add_executable(test_parser tests/test_parser.cpp)
target_link_libraries(test_parser PRIVATE blackbox_core)
add_test(NAME ParserAndValidatorTests COMMAND test_parser)
