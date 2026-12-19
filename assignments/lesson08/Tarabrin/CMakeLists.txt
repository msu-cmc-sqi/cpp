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
)

target_include_directories(core_lib PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(core_lib PUBLIC nlohmann_json::nlohmann_json)
target_link_libraries(core_lib PUBLIC CURL::libcurl)

add_executable(app examples/main.cpp)

target_link_libraries(app PRIVATE core_lib)