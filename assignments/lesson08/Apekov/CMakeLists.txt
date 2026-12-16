cmake_minimum_required(VERSION 3.16)
project(askfolder VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(CURL REQUIRED)

include(FetchContent)
FetchContent_Declare(
    nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.11.3
)
FetchContent_MakeAvailable(nlohmann_json)

add_library(askfolder_core
    src/storage.cpp
    src/search.cpp
    src/llm.cpp
)
target_include_directories(askfolder_core PUBLIC include)
target_link_libraries(askfolder_core PUBLIC CURL::libcurl nlohmann_json::nlohmann_json)

if(MSVC)
    target_compile_options(askfolder_core PRIVATE /W4 /utf-8)
else()
    target_compile_options(askfolder_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(askfolder src/main.cpp)
target_link_libraries(askfolder PRIVATE askfolder_core)

enable_testing()
add_executable(askfolder_tests tests/test_main.cpp)
target_link_libraries(askfolder_tests PRIVATE askfolder_core)
add_test(NAME unit_tests COMMAND askfolder_tests)