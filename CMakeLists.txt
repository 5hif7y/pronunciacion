cmake_minimum_required(VERSION 3.16)
project(pronunciacion VERSION 0.1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)

# Build libnativegui (core + X11/Win32, skip optional TUI/CLI/renderer/examples for fast build)
set(NATIVEGUI_BUILD_INPUT OFF CACHE BOOL "" FORCE)
set(NATIVEGUI_BUILD_CLI OFF CACHE BOOL "" FORCE)
set(NATIVEGUI_BUILD_TUI OFF CACHE BOOL "" FORCE)
set(NATIVEGUI_RENDERER OFF CACHE BOOL "" FORCE)
set(NATIVEGUI_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(NATIVEGUI_FREETYPE ON CACHE BOOL "" FORCE)

add_subdirectory(third_party/libnativegui)

find_package(PkgConfig REQUIRED)
pkg_check_modules(SNDFILE REQUIRED sndfile)
pkg_check_modules(PORTAUDIO REQUIRED portaudio-2.0)

# Core phonetics + DSP + ALIGN model static library (pure C11, GUI-independent)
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
    ${SNDFILE_INCLUDE_DIRS}
    ${PORTAUDIO_INCLUDE_DIRS}
)

target_link_libraries(pron_core PUBLIC
    ${SNDFILE_LIBRARIES}
    ${PORTAUDIO_LIBRARIES}
    m
)

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(pron_core PRIVATE -Wall -Wextra -Wpedantic -O2)
endif()

# Main GUI application (ALIGN port + L1->L2 Acoustic Judge in C11 + libnativegui)
add_executable(pronunciacion
    src/main.c
)

target_include_directories(pronunciacion PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/libnativegui/include
)

target_link_libraries(pronunciacion PRIVATE
    pron_core
    nativegui
    m
)

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(pronunciacion PRIVATE -Wall -Wextra -O2)
endif()

# Unit tests for DSP, Phonetics L1->L2 math, and CTC forced aligner
enable_testing()
add_executable(test_pron_core
    tests/test_dsp_phonetics.c
)
target_link_libraries(test_pron_core PRIVATE pron_core m)
add_test(NAME test_pron_core COMMAND test_pron_core)
