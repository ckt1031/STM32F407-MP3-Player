cmake_minimum_required(VERSION 3.22)

# Setup compiler settings
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)

# Define the build type
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE "Debug")
endif()

# Set the project name
set(CMAKE_PROJECT_NAME ELEC3300-Project)

string(TIMESTAMP FIRMWARE_BUILD_DATETIME "%Y-%m-%d %H:%M")

# Some panels using the same controller expose the XPT2046 axes in the opposite
# order. Keep the current orientation unless a board-specific build selects it.
option(XPT2046_REVERSED_DEFAULT
    "Start with the reversed XPT2046 touch orientation" OFF)

# Enable compile command to ease indexing with e.g. clangd
set(CMAKE_EXPORT_COMPILE_COMMANDS TRUE)

# Core project settings
project(${CMAKE_PROJECT_NAME} LANGUAGES C ASM)
message("Build type: " ${CMAKE_BUILD_TYPE})

include(FetchContent)

# Create an executable object type
add_executable(${CMAKE_PROJECT_NAME})

# Add STM32CubeMX generated sources
add_subdirectory(cmake/stm32cubemx)

# minimp3 is a source-only, single-header MP3 decoder. Keep it as an
# interface target so the public header is available to application sources;
# Application/Src/audio/minimp3.c provides the implementation translation unit.
FetchContent_Declare(
    minimp3
    GIT_REPOSITORY https://github.com/lieff/minimp3.git
    GIT_TAG 6238eb88e03afc2e7064f3002ed3b8d5d3716706 # master, 2026-11-18
)
FetchContent_MakeAvailable(minimp3)
add_library(minimp3 INTERFACE)
add_library(minimp3::minimp3 ALIAS minimp3)
target_include_directories(minimp3
    INTERFACE
        "${minimp3_SOURCE_DIR}"
)

# BlueKitchen BTstack runs on the STM32 as the BLE host. The ESP32-S3 is
# flashed with Espressif's HCI UART controller firmware and owns the radio.
FetchContent_Declare(
    btstack
    GIT_REPOSITORY https://github.com/bluekitchen/btstack.git
    GIT_TAG v1.8.3
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(btstack)

file(GLOB BTSTACK_SOURCES "${btstack_SOURCE_DIR}/src/*.c")
file(GLOB BTSTACK_BLE_SOURCES "${btstack_SOURCE_DIR}/src/ble/*.c")
# Codec and TLV variants need optional sources this firmware does not use.
list(REMOVE_ITEM BTSTACK_SOURCES
    "${btstack_SOURCE_DIR}/src/btstack_audio_generator.c"
    "${btstack_SOURCE_DIR}/src/btstack_lc3_google.c"
    "${btstack_SOURCE_DIR}/src/btstack_lc3plus_fraunhofer.c"
)
list(REMOVE_ITEM BTSTACK_BLE_SOURCES
    "${btstack_SOURCE_DIR}/src/ble/le_device_db_tlv.c")
add_library(btstack STATIC
    ${BTSTACK_SOURCES}
    ${BTSTACK_BLE_SOURCES}
    "${btstack_SOURCE_DIR}/platform/freertos/btstack_run_loop_freertos.c"
    "${btstack_SOURCE_DIR}/platform/freertos/btstack_uart_block_freertos.c"
    "${btstack_SOURCE_DIR}/3rd-party/rijndael/rijndael.c"
)
target_link_libraries(btstack PUBLIC stm32cubemx)
target_include_directories(btstack
    PUBLIC
        "${btstack_SOURCE_DIR}/src"
        "${btstack_SOURCE_DIR}/platform/embedded"
        "${btstack_SOURCE_DIR}/platform/freertos"
        "${btstack_SOURCE_DIR}/3rd-party/rijndael"
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/Application/Inc"
)

# Pick up application sources added to these directories on the next CMake build.
file(GLOB APPLICATION_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Application/Src/*.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/Application/Src/audio/*.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/Application/Src/ble/*.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/Application/Src/display/*.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/Application/Src/gpio/*.c"
)
file(GLOB UI_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Application/Src/ui/*.c"
)
list(APPEND APPLICATION_SOURCES ${UI_SOURCES})
# MP3 synthesis and per-sample PCM conversion must run in real time in Debug as
# well as Release. Keep the streaming/control code debuggable.
set_source_files_properties(
    Application/Src/audio/minimp3.c
    Application/Src/audio/audio_filter.c
    Application/Src/audio/audio_pcm_pipeline.c
    PROPERTIES COMPILE_OPTIONS "-O3")
target_sources(${CMAKE_PROJECT_NAME} PRIVATE ${APPLICATION_SOURCES})
target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/Application/Inc
)
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
    ARM_MATH_CM4
    FIRMWARE_BUILD_DATETIME="${FIRMWARE_BUILD_DATETIME}"
    XPT2046_REVERSED_DEFAULT=$<BOOL:${XPT2046_REVERSED_DEFAULT}>
)

# Remove the unavailable object library from the ARM C linker defaults.
list(REMOVE_ITEM CMAKE_C_IMPLICIT_LINK_LIBRARIES ob)

# Add linked libraries
target_link_libraries(${CMAKE_PROJECT_NAME}
    stm32cubemx
    minimp3::minimp3
    btstack
)
target_link_options(${CMAKE_PROJECT_NAME} PRIVATE
    -flto=1
    -Ofast
)
