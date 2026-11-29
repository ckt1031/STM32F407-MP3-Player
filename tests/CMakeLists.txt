cmake_minimum_required(VERSION 3.22)
project(STM32F4MusicPlayerHostTests LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
enable_testing()

option(HOST_TEST_SANITIZERS "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)

include(FetchContent)
FetchContent_Declare(
  unity
  GIT_REPOSITORY https://github.com/ThrowTheSwitch/Unity.git
  GIT_TAG b6763fbd9cedfacaa89e2ad9fd00d615a234e355 # v2.7.0
)
FetchContent_Declare(
  minimp3
  GIT_REPOSITORY https://github.com/lieff/minimp3.git
  GIT_TAG 6238eb88e03afc2e7064f3002ed3b8d5d3716706 # same as firmware
)
FetchContent_MakeAvailable(unity minimp3)

find_package(Python3 REQUIRED COMPONENTS Interpreter)
find_program(FFMPEG_EXECUTABLE ffmpeg REQUIRED)

set(app "${CMAKE_CURRENT_SOURCE_DIR}/../Application")
set(audio "${app}/Src/audio")

function(add_host_test name source)
  add_executable(${name} "${source}" ${ARGN})
  target_include_directories(${name} PRIVATE "${app}/Inc")
  target_compile_options(${name} PRIVATE -Wall -Wextra -Werror)
  target_link_libraries(${name} PRIVATE unity)
  if(HOST_TEST_SANITIZERS)
    target_compile_options(${name} PRIVATE -fsanitize=address,undefined
      -fno-sanitize-recover=undefined -fno-omit-frame-pointer)
    target_link_options(${name} PRIVATE -fsanitize=address,undefined)
  endif()
  add_test(NAME ${name} COMMAND ${name})
endfunction()

add_host_test(audio_filter audio/test_filter.c "${audio}/audio_filter.c")
add_host_test(audio_pcm audio/test_pcm_pipeline.c
  "${audio}/audio_pcm_pipeline.c" "${audio}/audio_filter.c")
add_host_test(audio_output audio/test_output.c)
add_host_test(audio_stream audio/test_stream.c "${audio}/minimp3.c"
  "${audio}/audio_pcm_pipeline.c" "${audio}/audio_duration.c"
  "${audio}/audio_filter.c")

target_include_directories(audio_output BEFORE PRIVATE audio/stubs)
target_include_directories(audio_stream BEFORE PRIVATE audio/stubs)
target_include_directories(audio_stream SYSTEM PRIVATE "${minimp3_SOURCE_DIR}")
target_link_libraries(audio_filter PRIVATE m)
target_link_libraries(audio_pcm PRIVATE m)
target_link_libraries(audio_stream PRIVATE m)

add_host_test(buttons buttons/test_buttons.c
  "${app}/Src/gpio/gpio_buttons.c" "${app}/Src/gpio/gpio_exti.c")
target_include_directories(buttons BEFORE PRIVATE buttons/stubs)

add_host_test(ble_player ble_player/test_player.c "${app}/Src/ble/ble_player.c")
target_include_directories(ble_player BEFORE PRIVATE ble_player/stubs)
add_host_test(ble_uart ble_uart/test_uart.c "${app}/Src/ble/ble_uart.c")
target_include_directories(ble_uart BEFORE PRIVATE ble_uart/stubs)

add_host_test(ui_music ui/test_music.c
  "${app}/Src/gpio/gpio_rotary_enc.c" "${app}/Src/ui/button.c")
target_include_directories(ui_music BEFORE PRIVATE ui/stubs)
add_host_test(ui_gfx ui/test_gfx.c
  "${app}/Src/ui/gfx.c" "${app}/Src/ui/font8x16.c")
add_host_test(xpt2046 touch/test_xpt2046.c "${app}/Src/display/xpt2046.c")
target_include_directories(xpt2046 BEFORE PRIVATE touch/stubs)
add_host_test(ui_gui_test ui/test_gui_test.c)
target_include_directories(ui_gui_test BEFORE PRIVATE ui/stubs)
add_host_test(ui_ble_settings ui/test_ble_settings.c
  "${app}/Src/ui/button.c")
target_include_directories(ui_ble_settings BEFORE PRIVATE ui/stubs)

set(fixtures "${CMAKE_CURRENT_BINARY_DIR}/fixtures")
add_test(NAME audio_fixtures COMMAND sh
  "${CMAKE_CURRENT_SOURCE_DIR}/audio/generate_fixtures.sh"
  "${fixtures}" "${FFMPEG_EXECUTABLE}" "${Python3_EXECUTABLE}")
set_tests_properties(audio_fixtures PROPERTIES FIXTURES_SETUP audio_files)
set_tests_properties(audio_stream PROPERTIES FIXTURES_REQUIRED audio_files
  WORKING_DIRECTORY "${fixtures}")
