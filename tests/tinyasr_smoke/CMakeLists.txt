cmake_minimum_required(VERSION 3.20)
project(tinyasr_smoke LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(TINYASR_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../third_party/tinyasr")

add_executable(tinyasr_smoke main.cpp)

target_include_directories(tinyasr_smoke PRIVATE "${TINYASR_ROOT}/include")

if(MSVC)
    target_compile_options(tinyasr_smoke PRIVATE /utf-8 /W4 /permissive-)
endif()

# TinyASR is built as a Rust staticlib (MSVC target): tinyasr.lib.
# The Rust standard library needs these Windows import libraries when linked from MSVC.
target_link_libraries(tinyasr_smoke PRIVATE
    "${TINYASR_ROOT}/target/release/tinyasr.lib"
    advapi32
    bcrypt
    ntdll
    synchronization
    ole32
    userenv
    ws2_32
)
