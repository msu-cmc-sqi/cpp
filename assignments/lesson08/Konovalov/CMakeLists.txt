cmake_minimum_required(VERSION 3.20)
project(student_kitchen VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)
set(JSON_BASE "https://github.com")
set(JSON_PATH "/nlohmann/json/releases/download/v3.11.3/json.tar.xz")
FetchContent_Declare(
    nlohmann_json
    URL "${JSON_BASE}${JSON_PATH}"
)
FetchContent_MakeAvailable(nlohmann_json)

find_package(CURL REQUIRED)

add_library(kitchen_core
    src/kitchen.cpp
    src/llm_client.cpp
)
target_include_directories(kitchen_core PUBLIC include)
target_link_libraries(kitchen_core PUBLIC nlohmann_json::nlohmann_json CURL::libcurl)

add_executable(student_kitchen src/main.cpp)
target_link_libraries(student_kitchen PRIVATE kitchen_core)

enable_testing()
add_executable(kitchen_tests tests/test_kitchen.cpp)
target_link_libraries(kitchen_tests PRIVATE kitchen_core)
add_test(NAME KitchenUnitTests COMMAND kitchen_tests)
