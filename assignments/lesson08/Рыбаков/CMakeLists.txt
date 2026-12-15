cmake_minimum_required(VERSION 3.20)
project(meeting_minutes LANGUAGES CXX)

find_package(nlohmann_json 3.11 REQUIRED)
find_package(CURL REQUIRED)
add_executable(minutes src/main.cpp src/protocol.cpp src/model.cpp)
target_compile_features(minutes PRIVATE cxx_std_20)
target_link_libraries(minutes PRIVATE nlohmann_json::nlohmann_json CURL::libcurl)
