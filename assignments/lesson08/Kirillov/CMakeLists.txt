cmake_minimum_required(VERSION 3.16)
project(orderdesk CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(OD_CORE cpp/engine.cpp cpp/llm.cpp)

add_executable(orderdesk cpp/main.cpp ${OD_CORE})
add_executable(test_engine cpp/test_engine.cpp ${OD_CORE})
add_executable(test_llm cpp/test_llm.cpp ${OD_CORE})
add_executable(test_state cpp/test_state.cpp ${OD_CORE})

target_include_directories(orderdesk PRIVATE cpp)
target_include_directories(test_engine PRIVATE cpp)
target_include_directories(test_llm PRIVATE cpp)
target_include_directories(test_state PRIVATE cpp)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(orderdesk PRIVATE -Wall -Wextra)
  target_compile_options(test_engine PRIVATE -Wall -Wextra)
  target_compile_options(test_llm PRIVATE -Wall -Wextra)
  target_compile_options(test_state PRIVATE -Wall -Wextra)
endif()

enable_testing()
add_test(NAME engine COMMAND test_engine ${CMAKE_CURRENT_SOURCE_DIR}/app/data.json)
add_test(NAME llm_unit COMMAND test_llm ${CMAKE_CURRENT_SOURCE_DIR}/app/data.json)
add_test(NAME state COMMAND test_state ${CMAKE_CURRENT_SOURCE_DIR}/app/data.json)
