cmake_minimum_required(VERSION 3.14)
project(ftLogger VERSION 1.0.0 LANGUAGES CXX)

find_package(Threads REQUIRED)

add_library(ftLogger STATIC src/ftLogger.cpp)
add_library(ftLogger::ftLogger ALIAS ftLogger)
target_include_directories(ftLogger PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(ftLogger PUBLIC cxx_std_20)
target_link_libraries(ftLogger PUBLIC Threads::Threads)

# The example is only built when this repo is built on its own.
if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
    add_executable(ftLoggerExample examples/main.cpp)
    target_link_libraries(ftLoggerExample PRIVATE ftLogger::ftLogger)
endif()
