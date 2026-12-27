cmake_minimum_required(VERSION 3.20)
project(almgren_chriss CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
add_compile_options(-Wall -Wextra -Wpedantic -Wshadow)

option(SANITIZE "Build with address and undefined behaviour sanitizers" OFF)
if(SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover)
  add_link_options(-fsanitize=address,undefined)
endif()

find_package(Threads REQUIRED)
add_library(execution src/execution.cpp)
target_include_directories(execution PUBLIC include)
target_link_libraries(execution PUBLIC Threads::Threads)

add_executable(almgren-chriss src/main.cpp)
target_link_libraries(almgren-chriss PRIVATE execution)

enable_testing()
add_executable(tests tests/tests.cpp)
target_link_libraries(tests PRIVATE execution)
add_test(NAME tests COMMAND tests)
