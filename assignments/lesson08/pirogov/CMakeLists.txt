cmake_minimum_required(VERSION 3.24)
project(note_cards LANGUAGES CXX)

include(FetchContent)
FetchContent_Declare(json
    URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_Declare(httplib
    URL https://github.com/yhirose/cpp-httplib/archive/refs/tags/v0.18.1.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(json httplib)

add_library(cards_core src/cards.cpp src/storage.cpp)
target_compile_features(cards_core PUBLIC cxx_std_17)
target_include_directories(cards_core PUBLIC include)
target_link_libraries(cards_core PUBLIC nlohmann_json::nlohmann_json)

add_executable(note_cards src/main.cpp src/model.cpp)
target_link_libraries(note_cards PRIVATE cards_core httplib::httplib)

include(CTest)
if(BUILD_TESTING)
    add_executable(cards_test tests/cards_test.cpp)
    target_link_libraries(cards_test PRIVATE cards_core)
    add_test(NAME cards_test COMMAND cards_test)
endif()

if(MSVC)
    target_compile_options(cards_core PUBLIC /utf-8)
endif()
