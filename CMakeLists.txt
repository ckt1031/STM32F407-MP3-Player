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

# Some panels using the same controller expose the XPT2046 axes in the opposite
# order. Keep the current orientation unless a board-specific build selects it.
option(XPT2046_REVERSED_DEFAULT
    "Start with the reversed XPT2046 touch orientation" OFF)
option(AUDIO_BENCHMARK "Collect playback timings and report them over USART1" OFF)
option(AUDIO_BENCHMARK_AUTORUN "Run the silent playback benchmark suite at boot" OFF)
option(AUDIO_BENCHMARK_INTEGRATION "Enable silent playback and BLE-driven UI taps for on-board integration tests" OFF)
set(AUDIO_BENCHMARK_HALF_FRAMES 2304 CACHE STRING
    "Stereo frames in each benchmark I2S half-buffer")
set(AUDIO_BENCHMARK_DURATION_MS 45000 CACHE STRING
    "Fixed duration of each automatic benchmark case in milliseconds")
set(AUDIO_BENCHMARK_MATRIX "full" CACHE STRING
    "Automatic benchmark matrix: full, stress, or speed")
set(AUDIO_BENCHMARK_TASK_PROFILE "current" CACHE STRING
    "Automatic benchmark task priorities: current, flat, or audio_below")
if(AUDIO_BENCHMARK_AUTORUN AND AUDIO_BENCHMARK_INTEGRATION)
    message(FATAL_ERROR "Select either the automatic sweep or the interactive integration benchmark")
endif()
set(UI_TOUCH_PERIOD_MS 20 CACHE STRING "UI touch polling timeout in milliseconds")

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
if(AUDIO_BENCHMARK OR AUDIO_BENCHMARK_AUTORUN OR AUDIO_BENCHMARK_INTEGRATION)
    # FreeRTOS and users of its static task types must share the same config.
    target_compile_definitions(stm32cubemx INTERFACE AUDIO_BENCHMARK)
endif()

# BlueKitchen's STM32F4 port preserves the byte waiting between H4 blocks
# by skipping the receive-start overrun clear. Apply that fix to USART2 in
# a build copy so the vendor HAL stays available for CubeMX regeneration.
set(HAL_UART_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_uart.c")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${HAL_UART_SOURCE}")
file(READ "${HAL_UART_SOURCE}" hal_uart_source)
set(hal_uart_rx_clear [=[  /* Clear the Overrun flag just before enabling the DMA Rx request: can be mandatory for the second transfer */
  __HAL_UART_CLEAR_OREFLAG(huart);]=])
string(FIND "${hal_uart_source}" "${hal_uart_rx_clear}" hal_uart_rx_clear_position)
if(hal_uart_rx_clear_position EQUAL -1)
    message(FATAL_ERROR "Review the BTstack USART2 DMA workaround for this STM32F4 HAL version")
endif()
string(REPLACE "${hal_uart_rx_clear}" [=[  /* USART2 H4: DR may already contain the first byte of the next block. */
  if (huart->Instance != USART2)
  {
    __HAL_UART_CLEAR_OREFLAG(huart);
  }]=] hal_uart_source "${hal_uart_source}")
set(patched_hal_uart "${CMAKE_CURRENT_BINARY_DIR}/stm32f4xx_hal_uart.c")
file(CONFIGURE OUTPUT "${patched_hal_uart}" CONTENT "${hal_uart_source}" @ONLY)
get_target_property(stm32_driver_sources STM32_Drivers SOURCES)
list(FILTER stm32_driver_sources EXCLUDE REGEX "/stm32f4xx_hal_uart[.]c$")
set_property(TARGET STM32_Drivers PROPERTY SOURCES "${stm32_driver_sources}")
target_sources(STM32_Drivers PRIVATE "${patched_hal_uart}")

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
    XPT2046_REVERSED_DEFAULT=$<BOOL:${XPT2046_REVERSED_DEFAULT}>
    UI_TOUCH_PERIOD_MS=${UI_TOUCH_PERIOD_MS}U
)
if(AUDIO_BENCHMARK_AUTORUN)
    target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE AUDIO_BENCHMARK_AUTORUN)
    math(EXPR AUDIO_BENCHMARK_HALF_SAMPLES
         "${AUDIO_BENCHMARK_HALF_FRAMES} * 2")
    target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
        AUDIO_OUTPUT_HALF_SAMPLES=${AUDIO_BENCHMARK_HALF_SAMPLES}U
        AUDIO_BENCHMARK_DURATION_MS=${AUDIO_BENCHMARK_DURATION_MS}U
    )
    if(AUDIO_BENCHMARK_MATRIX STREQUAL "stress")
        target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
            AUDIO_BENCHMARK_MATRIX_STRESS)
    elseif(AUDIO_BENCHMARK_MATRIX STREQUAL "speed")
        target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
            AUDIO_BENCHMARK_MATRIX_SPEED)
    elseif(NOT AUDIO_BENCHMARK_MATRIX STREQUAL "full")
        message(FATAL_ERROR "AUDIO_BENCHMARK_MATRIX must be full, stress, or speed")
    endif()
    if(AUDIO_BENCHMARK_TASK_PROFILE STREQUAL "flat")
        target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
            CONTROL_TASK_PRIORITY=osPriorityNormal
            STORAGE_TASK_PRIORITY=osPriorityNormal
            AUDIO_TASK_PRIORITY=osPriorityNormal
            BLE_TASK_PRIORITY=osPriorityNormal)
    elseif(AUDIO_BENCHMARK_TASK_PROFILE STREQUAL "audio_below")
        target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
            AUDIO_TASK_PRIORITY=osPriorityBelowNormal)
    elseif(NOT AUDIO_BENCHMARK_TASK_PROFILE STREQUAL "current")
        message(FATAL_ERROR "AUDIO_BENCHMARK_TASK_PROFILE must be current, flat, or audio_below")
    endif()
    target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
        AUDIO_BENCHMARK_MATRIX_NAME="${AUDIO_BENCHMARK_MATRIX}"
        AUDIO_BENCHMARK_TASK_PROFILE_NAME="${AUDIO_BENCHMARK_TASK_PROFILE}"
    )
endif()
if(AUDIO_BENCHMARK_INTEGRATION)
    target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE AUDIO_BENCHMARK_INTEGRATION)
endif()

# Remove the unavailable object library from the ARM C linker defaults.
list(REMOVE_ITEM CMAKE_C_IMPLICIT_LINK_LIBRARIES ob)

# Add linked libraries
target_link_libraries(${CMAKE_PROJECT_NAME}
    stm32cubemx
    minimp3::minimp3
    btstack
)
