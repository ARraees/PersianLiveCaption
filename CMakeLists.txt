cmake_minimum_required(VERSION 3.22)

# buildspec.json is the single source of truth for the project version,
# metadata and supported OBS SDK version.
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/buildspec.json" PLC_BUILDSPEC)
string(JSON PLC_VERSION GET "${PLC_BUILDSPEC}" version)
string(JSON PLC_DISPLAY_NAME GET "${PLC_BUILDSPEC}" displayName)
string(JSON PLC_REPOSITORY GET "${PLC_BUILDSPEC}" repository)
string(JSON PLC_OBS_MIN_VERSION GET "${PLC_BUILDSPEC}" obs minimumVersion)
string(JSON PLC_OBS_API_MAJOR GET "${PLC_BUILDSPEC}" obs api major)
string(JSON PLC_OBS_API_MINOR GET "${PLC_BUILDSPEC}" obs api minor)
string(JSON PLC_OBS_API_PATCH GET "${PLC_BUILDSPEC}" obs api patch)
if(NOT "${PLC_OBS_MIN_VERSION}" STREQUAL "${PLC_OBS_API_MAJOR}.${PLC_OBS_API_MINOR}.${PLC_OBS_API_PATCH}")
    message(FATAL_ERROR "buildspec.json: obs.minimumVersion must match obs.api major/minor/patch")
endif()

project(PersianLiveCaption
    VERSION ${PLC_VERSION}
    DESCRIPTION "${PLC_DISPLAY_NAME}"
    HOMEPAGE_URL "${PLC_REPOSITORY}"
    LANGUAGES CXX RC
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(PLC_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)

if(MSVC)
    add_compile_options(/utf-8 /W4 /permissive-)
    if(PLC_WARNINGS_AS_ERRORS)
        add_compile_options($<$<COMPILE_LANGUAGE:CXX>:/WX>)
    endif()
endif()

set(PLC_GENERATED_DIR "${CMAKE_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${PLC_GENERATED_DIR}")
configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/version.h.in"
    "${PLC_GENERATED_DIR}/version.h"
    @ONLY
)

find_program(POWERSHELL_EXECUTABLE powershell REQUIRED)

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
# Models: decompress the submodule's .gz models for runtime use.
# Runtime never downloads anything; the plugin loads the uncompressed files
# from its OBS data directory (data/obs-plugins/PersianLiveCaption/models).
# ---------------------------------------------------------------------------
set(PLC_MODEL_DIR "${CMAKE_BINARY_DIR}/models")
add_custom_command(
    OUTPUT "${PLC_MODEL_DIR}/en-fa.tzf" "${PLC_MODEL_DIR}/silero_vad.onnx"
    COMMAND "${POWERSHELL_EXECUTABLE}" -NoProfile -ExecutionPolicy Bypass
            -File "${CMAKE_CURRENT_SOURCE_DIR}/scripts/decompress_models.ps1"
            -SourceDir "${TINYASR_ROOT}/models"
            -DestDir "${PLC_MODEL_DIR}"
    DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/scripts/decompress_models.ps1"
        "${TINYASR_ROOT}/models/en-fa.tzf.gz"
        "${TINYASR_ROOT}/models/silero_vad.onnx.gz"
    COMMENT "Decompressing TinyASR models"
    VERBATIM
)
add_custom_target(plc_models ALL
    DEPENDS "${PLC_MODEL_DIR}/en-fa.tzf" "${PLC_MODEL_DIR}/silero_vad.onnx"
)

# ---------------------------------------------------------------------------
# Core library (independent of OBS; reused by plugin, tests and tools)
# ---------------------------------------------------------------------------
add_library(plc_core STATIC
    audio/audio_ring_buffer.cpp
    audio/streaming_resampler.cpp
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
    add_dependencies(tinyasr_streaming_test plc_models)

    set(PLC_TEST_ASR_MODEL "${PLC_MODEL_DIR}/en-fa.tzf")
    set(PLC_TEST_VAD_MODEL "${PLC_MODEL_DIR}/silero_vad.onnx")
    set(PLC_TEST_WAV "${CMAKE_CURRENT_SOURCE_DIR}/tests/data/fa_sample.wav")
    # Models are generated during the build, so only the source WAV fixture is
    # checked at configure time; running the test expects the build to be done.
    if(EXISTS "${PLC_TEST_WAV}")
        add_test(
            NAME tinyasr_streaming_test
            COMMAND tinyasr_streaming_test
                "${PLC_TEST_ASR_MODEL}" "${PLC_TEST_VAD_MODEL}" "${PLC_TEST_WAV}"
                "fa" "${CMAKE_CURRENT_BINARY_DIR}/tinyasr_streaming_test_out" "100"
        )
    endif()
endif()

# ---------------------------------------------------------------------------
# OBS Studio plugin (source with Properties panel; no Qt dependency)
# ---------------------------------------------------------------------------
option(PLC_BUILD_OBS_PLUGIN "Build the OBS Studio plugin" ON)
set(OBS_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/build/obs-studio-src" CACHE PATH
    "Path to a sparse checkout of the OBS Studio source (only libobs headers are needed)")
set(OBS_DLL "C:/Program Files/obs-studio/bin/64bit/obs.dll" CACHE FILEPATH
    "Path to the installed OBS Studio obs.dll")

if(PLC_BUILD_OBS_PLUGIN)
    set(OBS_INCLUDE_DIR "${OBS_SOURCE_DIR}/libobs")
    if(EXISTS "${OBS_INCLUDE_DIR}/obs.h" AND EXISTS "${OBS_DLL}")
        # OBS refuses plugins compiled against a newer libobs minor version, so
        # build against the oldest supported headers (32.1.x) to stay loadable
        # on both 32.1.x and newer releases.
        file(READ "${OBS_INCLUDE_DIR}/obs-config.h" _obs_config_header)
        if(_obs_config_header MATCHES "LIBOBS_API_MAJOR_VER[ \t]+([0-9]+)")
            set(_obs_api_major "${CMAKE_MATCH_1}")
        endif()
        if(_obs_config_header MATCHES "LIBOBS_API_MINOR_VER[ \t]+([0-9]+)")
            set(_obs_api_minor "${CMAKE_MATCH_1}")
        endif()
        if(DEFINED _obs_api_major AND DEFINED _obs_api_minor AND
           (NOT _obs_api_major EQUAL 32 OR NOT _obs_api_minor EQUAL 1))
            message(WARNING "OBS headers are ${_obs_api_major}.${_obs_api_minor}; "
                            "build against OBS 32.1.2 headers so the plugin loads "
                            "on OBS 32.1.x as well as newer releases.")
        endif()

        # obs-config.h includes a generated obsconfig.h; provide a minimal one.
        set(OBS_GENERATED_DIR "${CMAKE_BINARY_DIR}/generated/obs-sdk")
        file(MAKE_DIRECTORY "${OBS_GENERATED_DIR}")
        file(WRITE "${OBS_GENERATED_DIR}/obsconfig.h"
"#pragma once
#define OBS_DATA_PATH \"data\"
#define OBS_PLUGIN_PATH \"obs-plugins/64bit\"
#define OBS_PLUGIN_DESTINATION \"obs-plugins/64bit\"
#define OBS_RELEASE_CANDIDATE 0
#define OBS_BETA 0
")

        # OBS installations ship obs.dll without an import library. Generate one
        # from the DLL's export table using the MSVC toolchain.
        get_filename_component(_obs_linker_dir "${CMAKE_LINKER}" DIRECTORY)
        find_program(OBS_DUMPBIN_EXECUTABLE dumpbin HINTS "${_obs_linker_dir}" REQUIRED)
        find_program(OBS_LIB_EXECUTABLE lib HINTS "${_obs_linker_dir}" REQUIRED)
        set(OBS_SDK_DIR "${CMAKE_BINARY_DIR}/obs-sdk")
        set(OBS_IMPORT_LIB "${OBS_SDK_DIR}/obs.lib")
        set(OBS_DEF_FILE "${OBS_SDK_DIR}/obs.def")
        add_custom_command(
            OUTPUT "${OBS_IMPORT_LIB}"
            COMMAND "${POWERSHELL_EXECUTABLE}" -NoProfile -ExecutionPolicy Bypass
                    -File "${CMAKE_CURRENT_SOURCE_DIR}/scripts/gen_obs_import_lib.ps1"
                    -ObsDll "${OBS_DLL}"
                    -Dumpbin "${OBS_DUMPBIN_EXECUTABLE}"
                    -LibExe "${OBS_LIB_EXECUTABLE}"
                    -OutDef "${OBS_DEF_FILE}"
                    -OutLib "${OBS_IMPORT_LIB}"
            DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/scripts/gen_obs_import_lib.ps1"
                    "${OBS_DLL}"
            COMMENT "Generating OBS import library (obs.lib)"
            VERBATIM
        )
        add_custom_target(plc_obs_import_lib DEPENDS "${OBS_IMPORT_LIB}")

        set(PLC_PLUGIN_GENERATED_DIR "${CMAKE_BINARY_DIR}/generated/plugin")
        file(MAKE_DIRECTORY "${PLC_PLUGIN_GENERATED_DIR}")
        configure_file(
            "${CMAKE_CURRENT_SOURCE_DIR}/plugin/plugin.rc.in"
            "${PLC_PLUGIN_GENERATED_DIR}/plugin.rc"
            @ONLY
        )
        configure_file(
            "${CMAKE_CURRENT_SOURCE_DIR}/data/manifest.json.in"
            "${PLC_PLUGIN_GENERATED_DIR}/manifest.json"
            @ONLY
        )
        # Keep manifest.json in sync with buildspec.json metadata.
        file(READ "${PLC_PLUGIN_GENERATED_DIR}/manifest.json" _manifest_check)
        if(NOT _manifest_check MATCHES "\"version\": \"${PROJECT_VERSION}\"")
            message(FATAL_ERROR "Generated manifest.json version does not match buildspec.json")
        endif()

        add_library(PersianLiveCaption MODULE
            plugin/plugin.cpp
            plugin/plc_source.cpp
            "${PLC_PLUGIN_GENERATED_DIR}/plugin.rc"
        )
        set_target_properties(PersianLiveCaption PROPERTIES
            PREFIX ""
            OUTPUT_NAME "PersianLiveCaption"
        )
        target_include_directories(PersianLiveCaption SYSTEM PRIVATE
            "${OBS_INCLUDE_DIR}"
            "${OBS_GENERATED_DIR}"
            "${TINYASR_INCLUDE_DIR}"
        )
        target_compile_definitions(PersianLiveCaption PRIVATE
            PLC_VERSION="${PROJECT_VERSION}"
        )
        target_link_libraries(PersianLiveCaption PRIVATE
            plc_core
            "${OBS_IMPORT_LIB}"
        )
        add_dependencies(PersianLiveCaption plc_obs_import_lib plc_models)

        # Stage a drop-in OBS layout under build/dist.
        set(PLC_DIST_DIR "${CMAKE_BINARY_DIR}/dist")
        set(PLC_DIST_DATA_DIR "${PLC_DIST_DIR}/data/obs-plugins/PersianLiveCaption")
        add_custom_command(TARGET PersianLiveCaption POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${PLC_DIST_DIR}/obs-plugins/64bit"
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${PLC_DIST_DATA_DIR}/models"
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${PLC_DIST_DATA_DIR}/locale"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "$<TARGET_FILE:PersianLiveCaption>"
                    "${PLC_DIST_DIR}/obs-plugins/64bit/PersianLiveCaption.dll"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "${PLC_MODEL_DIR}/en-fa.tzf"
                    "${PLC_DIST_DATA_DIR}/models/en-fa.tzf"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "${PLC_MODEL_DIR}/silero_vad.onnx"
                    "${PLC_DIST_DATA_DIR}/models/silero_vad.onnx"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "${CMAKE_CURRENT_SOURCE_DIR}/data/locale/en-US.ini"
                    "${PLC_DIST_DATA_DIR}/locale/en-US.ini"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "${CMAKE_CURRENT_SOURCE_DIR}/data/locale/fa-IR.ini"
                    "${PLC_DIST_DATA_DIR}/locale/fa-IR.ini"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "${CMAKE_CURRENT_SOURCE_DIR}/data/locale/fa-IR.ini"
                    "${PLC_DIST_DATA_DIR}/locale/fa.ini"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "${PLC_PLUGIN_GENERATED_DIR}/manifest.json"
                    "${PLC_DIST_DATA_DIR}/manifest.json"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE"
                    "${PLC_DIST_DATA_DIR}/LICENSE"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "${CMAKE_CURRENT_SOURCE_DIR}/THIRD_PARTY_NOTICES.txt"
                    "${PLC_DIST_DATA_DIR}/THIRD_PARTY_NOTICES.txt"
            COMMENT "Staging PersianLiveCaption plugin layout into dist"
            VERBATIM
        )

        # Standard OBS drop-in layout for `cmake --install --prefix <dir>`.
        install(TARGETS PersianLiveCaption
            LIBRARY DESTINATION obs-plugins/64bit
            RUNTIME DESTINATION obs-plugins/64bit
        )
        install(FILES
            "${PLC_MODEL_DIR}/en-fa.tzf"
            "${PLC_MODEL_DIR}/silero_vad.onnx"
            DESTINATION data/obs-plugins/PersianLiveCaption/models
        )
        install(FILES
            "${CMAKE_CURRENT_SOURCE_DIR}/data/locale/en-US.ini"
            "${CMAKE_CURRENT_SOURCE_DIR}/data/locale/fa-IR.ini"
            DESTINATION data/obs-plugins/PersianLiveCaption/locale
        )
        install(FILES
            "${CMAKE_CURRENT_SOURCE_DIR}/data/locale/fa-IR.ini"
            DESTINATION data/obs-plugins/PersianLiveCaption/locale
            RENAME fa.ini
        )
        install(FILES
            "${PLC_PLUGIN_GENERATED_DIR}/manifest.json"
            "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE"
            "${CMAKE_CURRENT_SOURCE_DIR}/THIRD_PARTY_NOTICES.txt"
            DESTINATION data/obs-plugins/PersianLiveCaption
        )
    else()
        message(WARNING "OBS plugin skipped: missing ${OBS_INCLUDE_DIR}/obs.h or ${OBS_DLL}. "
                        "Set OBS_SOURCE_DIR and OBS_DLL, or -DPLC_BUILD_OBS_PLUGIN=OFF.")
    endif()
endif()

# ---------------------------------------------------------------------------
# EXE installer and uninstaller (native Win32; no PowerShell at install time)
# ---------------------------------------------------------------------------
option(PLC_BUILD_INSTALLER "Build the PersianLiveCaption-Setup.exe installer" ON)
if(PLC_BUILD_INSTALLER AND TARGET PersianLiveCaption)
    set(PLC_INSTALLER_GENERATED_DIR "${CMAKE_BINARY_DIR}/generated/installer")
    file(MAKE_DIRECTORY "${PLC_INSTALLER_GENERATED_DIR}")

    set(PLC_RESOURCE_IDS "${CMAKE_CURRENT_SOURCE_DIR}/installer/resource_ids.h")
    set(PLC_ICON "${CMAKE_CURRENT_SOURCE_DIR}/assets/app.ico")
    configure_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/installer/uninstaller.manifest"
        "${PLC_INSTALLER_GENERATED_DIR}/uninstaller.manifest"
        @ONLY
    )
    set(PLC_UNINSTALLER_MANIFEST "${PLC_INSTALLER_GENERATED_DIR}/uninstaller.manifest")
    configure_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/installer/uninstaller_resources.rc.in"
        "${PLC_INSTALLER_GENERATED_DIR}/uninstaller_resources.rc"
        @ONLY
    )

    add_executable(plc_uninstaller WIN32
        installer/uninstaller.cpp
        "${PLC_INSTALLER_GENERATED_DIR}/uninstaller_resources.rc"
    )
    set_target_properties(plc_uninstaller PROPERTIES
        OUTPUT_NAME "UNINSTALL_PersianLiveCaption"
    )
    target_include_directories(plc_uninstaller PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/installer"
        "${PLC_GENERATED_DIR}"
        "${PLC_INSTALLER_GENERATED_DIR}"
    )
    target_link_libraries(plc_uninstaller PRIVATE advapi32 shell32 ole32 comctl32 version)
    if(MSVC)
        target_link_options(plc_uninstaller PRIVATE /MANIFEST:NO)
    endif()

    configure_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/installer/installer.manifest"
        "${PLC_INSTALLER_GENERATED_DIR}/installer.manifest"
        @ONLY
    )
    set(PLC_INSTALLER_MANIFEST "${PLC_INSTALLER_GENERATED_DIR}/installer.manifest")
    set(PLC_PAYLOAD_DLL "$<TARGET_FILE:PersianLiveCaption>")
    set(PLC_PAYLOAD_ASR "${PLC_MODEL_DIR}/en-fa.tzf")
    set(PLC_PAYLOAD_VAD "${PLC_MODEL_DIR}/silero_vad.onnx")
    set(PLC_PAYLOAD_UNINSTALL "$<TARGET_FILE:plc_uninstaller>")
    set(PLC_PAYLOAD_LOCALE_EN "${CMAKE_CURRENT_SOURCE_DIR}/data/locale/en-US.ini")
    set(PLC_PAYLOAD_LOCALE_FA "${CMAKE_CURRENT_SOURCE_DIR}/data/locale/fa-IR.ini")
    set(PLC_PAYLOAD_MANIFEST "${PLC_PLUGIN_GENERATED_DIR}/manifest.json")
    set(PLC_PAYLOAD_LICENSE "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE")
    set(PLC_PAYLOAD_NOTICES "${CMAKE_CURRENT_SOURCE_DIR}/THIRD_PARTY_NOTICES.txt")
    configure_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/installer/installer_resources.rc.in"
        "${PLC_INSTALLER_GENERATED_DIR}/installer_resources.configured.rc"
        @ONLY
    )
    file(GENERATE
        OUTPUT "${PLC_INSTALLER_GENERATED_DIR}/installer_resources_$<CONFIG>.rc"
        INPUT "${PLC_INSTALLER_GENERATED_DIR}/installer_resources.configured.rc"
    )

    add_executable(PersianLiveCaption-Setup WIN32
        installer/installer.cpp
    )
    target_sources(PersianLiveCaption-Setup PRIVATE
        "${PLC_INSTALLER_GENERATED_DIR}/installer_resources_$<CONFIG>.rc"
    )
    set_target_properties(PersianLiveCaption-Setup PROPERTIES
        OUTPUT_NAME "PersianLiveCaption-Setup"
    )
    target_include_directories(PersianLiveCaption-Setup PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/installer"
        "${PLC_GENERATED_DIR}"
        "${PLC_INSTALLER_GENERATED_DIR}"
    )
    target_compile_definitions(PersianLiveCaption-Setup PRIVATE
        PLC_MIN_OBS_VERSION_MAJOR=${PLC_OBS_API_MAJOR}
        PLC_MIN_OBS_VERSION_MINOR=${PLC_OBS_API_MINOR}
        PLC_MIN_OBS_VERSION_PATCH=${PLC_OBS_API_PATCH}
    )
    target_link_libraries(PersianLiveCaption-Setup PRIVATE
        advapi32 shell32 ole32 comctl32 version)
    add_dependencies(PersianLiveCaption-Setup PersianLiveCaption plc_uninstaller plc_models)
    if(MSVC)
        target_link_options(PersianLiveCaption-Setup PRIVATE /MANIFEST:NO)
    endif()

    add_custom_command(TARGET PersianLiveCaption-Setup POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "$<TARGET_FILE:PersianLiveCaption-Setup>"
                "${CMAKE_BINARY_DIR}/dist/PersianLiveCaption-Setup.exe"
        COMMENT "Staging EXE installer into dist"
        VERBATIM
    )
    install(TARGETS PersianLiveCaption-Setup
        RUNTIME DESTINATION .
    )
endif()
