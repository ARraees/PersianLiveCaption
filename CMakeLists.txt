cmake_minimum_required(VERSION 3.20)
project(PersianLiveCaption LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(/utf-8 /W4 /permissive-)
endif()

# ---------------------------------------------------------------------------
# TinyASR static library (built from the submodule with the C API enabled)
# ---------------------------------------------------------------------------
set(TINYASR_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/third_party/tinyasr")
set(TINYASR_INCLUDE_DIR "${TINYASR_ROOT}/include")

find_program(CARGO_EXECUTABLE cargo REQUIRED)

add_custom_target(tinyasr_build
    COMMAND "${CARGO_EXECUTABLE}" build --release --features c-api
    WORKING_DIRECTORY "${TINYASR_ROOT}"
    COMMENT "Building TinyASR static library (cargo build --release --features c-api)"
    VERBATIM
)

add_library(tinyasr STATIC IMPORTED GLOBAL)
set_target_properties(tinyasr PROPERTIES
    IMPORTED_LOCATION "${TINYASR_ROOT}/target/release/tinyasr.lib"
)

# ---------------------------------------------------------------------------
# Core library (independent of OBS; reused by plugin, tests and tools)
# ---------------------------------------------------------------------------
add_library(plc_core STATIC
    audio/wav_reader.cpp
    output/txt_file_writer.cpp
    speech/tinyasr_recognizer.cpp
    transcript/transcript.cpp
)

target_include_directories(plc_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_include_directories(plc_core SYSTEM PRIVATE "${TINYASR_INCLUDE_DIR}")
target_link_libraries(plc_core PUBLIC
    tinyasr
    advapi32
    bcrypt
    ntdll
    synchronization
    ole32
    userenv
    ws2_32
)
add_dependencies(plc_core tinyasr_build)

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------
include(CTest)
if(BUILD_TESTING)
    add_executable(core_tests tests/core_tests.cpp)
    target_link_libraries(core_tests PRIVATE plc_core)
    add_test(NAME core_tests COMMAND core_tests)

    add_executable(tinyasr_streaming_test tests/tinyasr_streaming_test.cpp)
    target_link_libraries(tinyasr_streaming_test PRIVATE plc_core)

    set(PLC_TEST_ASR_MODEL "${CMAKE_CURRENT_SOURCE_DIR}/build/models/en-fa.tzf")
    set(PLC_TEST_VAD_MODEL "${CMAKE_CURRENT_SOURCE_DIR}/build/models/silero_vad.onnx")
    set(PLC_TEST_WAV "${CMAKE_CURRENT_SOURCE_DIR}/tests/data/fa_sample.wav")
    if(EXISTS "${PLC_TEST_ASR_MODEL}" AND EXISTS "${PLC_TEST_VAD_MODEL}" AND EXISTS "${PLC_TEST_WAV}")
        add_test(
            NAME tinyasr_streaming_test
            COMMAND tinyasr_streaming_test
                "${PLC_TEST_ASR_MODEL}" "${PLC_TEST_VAD_MODEL}" "${PLC_TEST_WAV}"
                "fa" "${CMAKE_CURRENT_BINARY_DIR}/tinyasr_streaming_test_out" "100"
        )
    endif()
endif()
