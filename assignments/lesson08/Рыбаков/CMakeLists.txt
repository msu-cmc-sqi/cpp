cmake_minimum_required(VERSION 3.20)
project(meeting_minutes LANGUAGES CXX)

find_package(nlohmann_json 3.11 REQUIRED)
find_package(CURL REQUIRED)
add_executable(minutes src/main.cpp src/protocol.cpp src/model.cpp src/storage.cpp)
target_compile_features(minutes PRIVATE cxx_std_20)
target_include_directories(minutes PRIVATE include)
target_link_libraries(minutes PRIVATE nlohmann_json::nlohmann_json CURL::libcurl)

include(CTest)
if(BUILD_TESTING)
    add_executable(protocol_tests tests/protocol_tests.cpp src/protocol.cpp)
    target_compile_features(protocol_tests PRIVATE cxx_std_20)
    target_include_directories(protocol_tests PRIVATE include)
    target_link_libraries(protocol_tests PRIVATE nlohmann_json::nlohmann_json)
    add_test(NAME protocol_unit COMMAND protocol_tests)
    add_test(NAME cli_edit_and_export COMMAND ${CMAKE_COMMAND}
        -DMINUTES=$<TARGET_FILE:minutes>
        -DEXAMPLES=${CMAKE_CURRENT_SOURCE_DIR}/examples
        -DWORK=${CMAKE_CURRENT_BINARY_DIR}/cli-test
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_test.cmake)
endif()
