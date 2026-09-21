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

# Keep the firmware artifact name independent from the CMake project name.
set(FIRMWARE_TARGET firmware CACHE STRING "Name of the firmware build target")

# Enable CMake support for C and ASM. All application dependencies are C.
enable_language(C ASM)

# Create an executable object type
add_executable(${FIRMWARE_TARGET})

# Add STM32CubeMX generated sources
add_subdirectory(cmake/stm32cubemx)

# LVGL provides its own CMake target. The project has not selected a display,
# input device, or memory policy yet, so use LVGL's documented internal
# defaults until those hardware decisions are made.
set(LV_CONF_SKIP ON CACHE BOOL "Build LVGL without a project lv_conf.h")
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

# FatFS is source-only in the ST middleware repository. Include the generic
# disk glue and bare-metal system hooks, but leave the physical media driver
# to the application layer (SD, USB, RAM disk, etc.).
FetchContent_Declare(
    fatfs
    GIT_REPOSITORY https://github.com/STMicroelectronics/stm32-mw-fatfs.git
    GIT_TAG 710f8ced97d724f1bb9e4d5baa9f738d27b87f83 # r0.15_stm32cube_20241220
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(fatfs)

set(FATFS_CONFIG_DIR "${CMAKE_CURRENT_BINARY_DIR}/fatfs-config")
file(MAKE_DIRECTORY "${FATFS_CONFIG_DIR}")
configure_file(
    "${fatfs_SOURCE_DIR}/source/ffconf_template.h"
    "${FATFS_CONFIG_DIR}/ffconf.h"
    COPYONLY
)

add_library(fatfs STATIC
    "${fatfs_SOURCE_DIR}/source/ff.c"
    "${fatfs_SOURCE_DIR}/source/ffunicode.c"
    "${fatfs_SOURCE_DIR}/source/ffsystem_baremetal.c"
    "${fatfs_SOURCE_DIR}/source/diskio.c"
    "${fatfs_SOURCE_DIR}/source/ff_gen_drv.c"
)
add_library(fatfs::fatfs ALIAS fatfs)
target_include_directories(fatfs
    PUBLIC
        "${fatfs_SOURCE_DIR}/source"
        "${FATFS_CONFIG_DIR}"
)

# minimp3 is a source-only, single-header MP3 decoder. Keep it as an
# interface target so the public header is available to application sources;
# Core/Src/minimp3.c provides the one implementation translation unit.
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

# Link directories setup
target_link_directories(${FIRMWARE_TARGET} PRIVATE
    # Add user defined library search paths
)

# Add sources to executable
target_sources(${FIRMWARE_TARGET} PRIVATE
    # Small, source-level integrations kept in the application tree.
    ${CMAKE_CURRENT_SOURCE_DIR}/Core/Src/minimp3.c
)

# Add include paths
target_include_directories(${FIRMWARE_TARGET} PRIVATE
    # Add user defined include paths
)

# Add project symbols (macros)
target_compile_definitions(${FIRMWARE_TARGET} PRIVATE
    # Add user defined symbols
)

# Remove the unavailable object library from the ARM C linker defaults.
list(REMOVE_ITEM CMAKE_C_IMPLICIT_LINK_LIBRARIES ob)

# Add linked libraries
target_link_libraries(${FIRMWARE_TARGET}
    stm32cubemx
    fatfs::fatfs
    lvgl::lvgl
    minimp3::minimp3
    # Add user defined libraries
)

# Produce the formats accepted by STM32CubeProgrammer alongside the ELF.
add_custom_command(TARGET ${FIRMWARE_TARGET} POST_BUILD
    COMMAND ${CMAKE_OBJCOPY}
        -O ihex
        $<TARGET_FILE:${FIRMWARE_TARGET}>
        ${CMAKE_CURRENT_BINARY_DIR}/${FIRMWARE_TARGET}.hex
    COMMAND ${CMAKE_OBJCOPY}
        -O binary
        $<TARGET_FILE:${FIRMWARE_TARGET}>
        ${CMAKE_CURRENT_BINARY_DIR}/${FIRMWARE_TARGET}.bin
    COMMENT "Generating ${FIRMWARE_TARGET}.hex and ${FIRMWARE_TARGET}.bin"
)
