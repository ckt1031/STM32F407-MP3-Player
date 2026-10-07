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

# Create an executable object type
add_executable(${CMAKE_PROJECT_NAME})

# Add STM32CubeMX generated sources
add_subdirectory(cmake/stm32cubemx)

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
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(lvgl)
target_include_directories(lvgl PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
# Supply FreeRTOS config, port headers, and MCU definitions to LVGL.
target_link_libraries(lvgl PRIVATE stm32cubemx)

# minimp3 is a source-only, single-header MP3 decoder. Keep it as an
# interface target so the public header is available to application sources;
# Application/Src/minimp3.c provides the one implementation translation unit.
FetchContent_Declare(
    minimp3
    GIT_REPOSITORY https://github.com/lieff/minimp3.git
    GIT_TAG ea99364f61c14656440e8d77e9c233ccf3124633 # master, 2026-09-21
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(minimp3)
add_library(minimp3 INTERFACE)
add_library(minimp3::minimp3 ALIAS minimp3)
target_include_directories(minimp3
    INTERFACE
        "${minimp3_SOURCE_DIR}"
)

# LwESP core and its CMSIS-RTOS2 port; optional apps are not built.
FetchContent_Declare(
    lwesp
    GIT_REPOSITORY https://github.com/MaJerle/lwesp.git
    GIT_TAG 93c630ea86c360345e50aee94054a9b9c2dabf2c
    GIT_SHALLOW TRUE
    SOURCE_SUBDIR lwesp
)
set(LWESP_SYS_PORT cmsis_os)
set(LWESP_OPTS_FILE "${CMAKE_CURRENT_SOURCE_DIR}/Application/Inc/lwesp_opts.h")
FetchContent_MakeAvailable(lwesp)
target_include_directories(lwesp BEFORE PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/Application/Inc/lwesp_port"
)
target_link_libraries(lwesp PRIVATE stm32cubemx)
set_target_properties(lwesp_api lwesp_apps PROPERTIES EXCLUDE_FROM_ALL TRUE)

# Pick up application sources added to this directory on the next CMake build.
file(GLOB APPLICATION_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Application/Src/*.c"
)
target_sources(${CMAKE_PROJECT_NAME} PRIVATE ${APPLICATION_SOURCES})
target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/Application/Inc
)
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE ARM_MATH_CM4)

# Remove the unavailable object library from the ARM C linker defaults.
list(REMOVE_ITEM CMAKE_C_IMPLICIT_LINK_LIBRARIES ob)

# Add linked libraries
target_link_libraries(${CMAKE_PROJECT_NAME}
    stm32cubemx
    lvgl::lvgl
    minimp3::minimp3
    lwesp
)

# Produce the formats accepted by STM32CubeProgrammer alongside the ELF.
add_custom_command(TARGET ${CMAKE_PROJECT_NAME} POST_BUILD
    COMMAND ${CMAKE_OBJCOPY}
        -O ihex
        $<TARGET_FILE:${CMAKE_PROJECT_NAME}>
        ${CMAKE_CURRENT_BINARY_DIR}/${CMAKE_PROJECT_NAME}.hex
    COMMAND ${CMAKE_OBJCOPY}
        -O binary
        $<TARGET_FILE:${CMAKE_PROJECT_NAME}>
        ${CMAKE_CURRENT_BINARY_DIR}/${CMAKE_PROJECT_NAME}.bin
    COMMENT "Generating ${CMAKE_PROJECT_NAME}.hex and ${CMAKE_PROJECT_NAME}.bin"
)
