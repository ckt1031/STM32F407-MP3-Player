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

# Enable compile command to ease indexing with e.g. clangd
set(CMAKE_EXPORT_COMPILE_COMMANDS TRUE)

# Core project settings
project(${CMAKE_PROJECT_NAME} LANGUAGES C ASM)
message("Build type: " ${CMAKE_BUILD_TYPE})

include(FetchContent)

option(APP_UI_SELFTEST
    "Build the standalone ILI9341/XPT2046 display self-test without LVGL"
    OFF)

# Create an executable object type
add_executable(${CMAKE_PROJECT_NAME})

# Add STM32CubeMX generated sources
add_subdirectory(cmake/stm32cubemx)

if(NOT APP_UI_SELFTEST)
    # Use the project's small RGB565/ILI9341 configuration.
    set(LV_CONF_SKIP OFF CACHE BOOL "Use the project lv_conf.h" FORCE)
    set(LV_BUILD_LVGL_H_SIMPLE_INCLUDE ON CACHE BOOL "Use simple LVGL includes")
    set(LV_BUILD_INSTALL OFF CACHE BOOL "Do not install LVGL from the firmware build")
    set(LV_BUILD_TESTS OFF CACHE BOOL "Do not build LVGL tests")
    set(CONFIG_LV_BUILD_DEMOS OFF CACHE BOOL "Do not build LVGL demos")
    set(CONFIG_LV_BUILD_EXAMPLES OFF CACHE BOOL "Do not build LVGL examples")
    set(CONFIG_LV_USE_THORVG OFF CACHE BOOL "Do not build LVGL's optional ThorVG backend")

    FetchContent_Declare(
        lvgl
        GIT_REPOSITORY https://github.com/lvgl/lvgl.git
        GIT_TAG 80ca777e37a2b176770726a02e07a6fb79ef0b39 # v9.6.0
    )
    FetchContent_MakeAvailable(lvgl)
    target_include_directories(lvgl PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
    # Supply FreeRTOS config, port headers, and MCU definitions to LVGL.
    target_link_libraries(lvgl PRIVATE stm32cubemx)
    # LVGL is a static library, so its link options are not used. Optimize its
    # objects here and supply the matching LTO options when linking the firmware.
    # IPO also selects the GCC LTO-aware archiver (gcc-ar) for the library.
    target_compile_options(lvgl PRIVATE
        -Ofast
        -ffunction-sections
        -fdata-sections
    )
    set_property(TARGET lvgl PROPERTY INTERPROCEDURAL_OPTIMIZATION TRUE)
endif()

# minimp3 is a source-only, single-header MP3 decoder. Keep it as an
# interface target so the public header is available to application sources;
# Application/Src/audio/minimp3.c provides the implementation translation unit.
FetchContent_Declare(
    minimp3
    GIT_REPOSITORY https://github.com/lieff/minimp3.git
    GIT_TAG ea99364f61c14656440e8d77e9c233ccf3124633 # master, 2026-09-21
)
FetchContent_MakeAvailable(minimp3)
add_library(minimp3 INTERFACE)
add_library(minimp3::minimp3 ALIAS minimp3)
target_include_directories(minimp3
    INTERFACE
        "${minimp3_SOURCE_DIR}"
)

# Pick up application sources added to these directories on the next CMake build.
file(GLOB APPLICATION_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Application/Src/*.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/Application/Src/audio/*.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/Application/Src/ble/*.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/Application/Src/gpio/*.c"
)
if(APP_UI_SELFTEST)
    list(REMOVE_ITEM APPLICATION_SOURCES
        "${CMAKE_CURRENT_SOURCE_DIR}/Application/Src/lcd.c")
    file(GLOB SELFTEST_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/Application/Src/display/*.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/Application/Src/ui/*.c"
    )
    list(APPEND APPLICATION_SOURCES ${SELFTEST_SOURCES})
else()
    file(GLOB GUI_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/Application/Src/gui/*.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/Application/Src/gui/pages/*.c"
    )
    list(APPEND APPLICATION_SOURCES ${GUI_SOURCES})
endif()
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
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE ARM_MATH_CM4)
if(APP_UI_SELFTEST)
    target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE APP_UI_SELFTEST)
endif()

# Remove the unavailable object library from the ARM C linker defaults.
list(REMOVE_ITEM CMAKE_C_IMPLICIT_LINK_LIBRARIES ob)

# Add linked libraries
target_link_libraries(${CMAKE_PROJECT_NAME}
    stm32cubemx
    minimp3::minimp3
)
if(NOT APP_UI_SELFTEST)
    target_link_libraries(${CMAKE_PROJECT_NAME} lvgl::lvgl)
endif()
target_link_options(${CMAKE_PROJECT_NAME} PRIVATE
    -flto=1
    -Ofast
)
