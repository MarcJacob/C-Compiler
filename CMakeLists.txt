cmake_minimum_required(VERSION 3.20)
set(CMAKE_C_COMPILER clang)
set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

project(MyC_Compiler C)

add_executable(MyC_Compiler
    src/main.c )

target_include_directories(MyC_Compiler PRIVATE
    ${CMAKE_SOURCE_DIR}/include
)
