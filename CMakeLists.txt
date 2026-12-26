cmake_minimum_required(VERSION 3.16)
project(pronunciacion VERSION 0.1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)

if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/libnativegui/CMakeLists.txt")
    message(FATAL_ERROR "Falta third_party/libnativegui. Clonalo con: git clone https://github.com/5hif7y/libnativegui third_party/libnativegui")
endif()

# Build libnativegui (core + X11/Win32, skip optional TUI/CLI/renderer/examples for fast build)
set(NATIVEGUI_BUILD_INPUT OFF CACHE BOOL "" FORCE)
set(NATIVEGUI_BUILD_CLI OFF CACHE BOOL "" FORCE)
set(NATIVEGUI_BUILD_TUI OFF CACHE BOOL "" FORCE)
set(NATIVEGUI_RENDERER OFF CACHE BOOL "" FORCE)
set(NATIVEGUI_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(NATIVEGUI_FREETYPE ON CACHE BOOL "" FORCE)

add_subdirectory(third_party/libnativegui)

if(UNIX)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(SNDFILE REQUIRED IMPORTED_TARGET sndfile)
    pkg_check_modules(PORTAUDIO REQUIRED IMPORTED_TARGET portaudio-2.0)
    set(PRON_AUDIO_LIBS PkgConfig::SNDFILE PkgConfig::PORTAUDIO m)
else()
    find_package(SndFile CONFIG REQUIRED)
    find_package(portaudio CONFIG REQUIRED)
    set(PRON_AUDIO_LIBS SndFile::sndfile portaudio)
endif()

# Core phonetics + DSP + Klatt synth + ALIGN model static library (pure C11, GUI-independent)
add_library(pron_core STATIC
    src/dsp.c
    src/phonetics.c
    src/synth.c
    src/ctc_align.c
    src/align_model.c
    src/audio_io.c
)

target_include_directories(pron_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(pron_core PUBLIC
    ${PRON_AUDIO_LIBS}
)

# Optional ONNX Runtime C API detection for neural wav2vec2/MMS CTC posteriors
find_path(ONNXRUNTIME_INCLUDE_DIR NAMES onnxruntime_c_api.h PATH_SUFFIXES onnxruntime onnxruntime/core/session)
find_library(ONNXRUNTIME_LIB NAMES onnxruntime)
if(ONNXRUNTIME_INCLUDE_DIR AND ONNXRUNTIME_LIB)
    message(STATUS "ONNX Runtime found: enabling neural CTC posterior support (${ONNXRUNTIME_LIB})")
    target_compile_definitions(pron_core PUBLIC PRON_HAS_ONNXRUNTIME=1)
    target_include_directories(pron_core PUBLIC ${ONNXRUNTIME_INCLUDE_DIR})
    target_link_libraries(pron_core PUBLIC ${ONNXRUNTIME_LIB})
else()
    message(STATUS "ONNX Runtime not found: using built-in C11 acoustic CTC forced aligner")
endif()

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(pron_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Main native GUI application (libnativegui + ALIGN + L1->L2 Judge)
add_executable(pronunciacion
    src/main.c
)

target_link_libraries(pronunciacion PRIVATE
    pron_core
    nativegui
)

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(pronunciacion PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Unit tests for DSP, Klatt synth, phonetics, CTC aligner, and ALIGN model
enable_testing()
add_executable(test_pron_core
    tests/test_dsp_phonetics.c
)
target_link_libraries(test_pron_core PRIVATE pron_core)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(test_pron_core PRIVATE -Wall -Wextra -Wpedantic)
endif()
add_test(NAME test_pron_core COMMAND test_pron_core)
