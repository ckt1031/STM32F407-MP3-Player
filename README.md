# ELEC3300 Project (Group 32)

The firmware initializes the MP3 decoder and TIM4 rotary encoder, then starts
three FreeRTOS tasks. `UserInterface` runs the LVGL display and shows the player
title; `Storage` and `Audio` are placeholders that currently loop with
`osDelay(1)`. File reading, playback, and control actions are not implemented.

Application code lives in `Application/Src` with public headers in
`Application/Inc`. `audio.c` owns and initializes the decoder state; `lcd.c`
owns the display driver and the initial title label. HAL, FatFs, LVGL, and
minimp3 are retained for integration.

## Hardware reference

- [Pin assignments and their uses](docs/PINS.md)
- [STM32CubeMX configuration](docs/CONFIG.md)

## Basic Commands

The GitHub Actions workflow builds both Debug and Release firmware with the
ARM GNU toolchain (`arm-none-eabi-gcc`) using the checked-in CMake presets.
Each build produces an ELF, Intel HEX, and raw binary image.

On the first configure, CMake downloads pinned revisions of LVGL and minimp3
into the build directory's `_deps` folder. FatFs is supplied by the CubeMX
generated project files.

minimp3 is an MP3 decoder for playback; it is not an MP3 encoder. If the
application must encode microphone/PCM data to MP3, a separate encoder is
still required.

Build locally:

```bash
cmake --preset Debug
cmake --build --preset Debug
```

Regenerate the project with the installed STM32CubeMX on macOS:

```bash
mise run cubemx-generate
```

This generates the local command script before invoking CubeMX, then formats
the generated Core sources. Review regenerated files before keeping them.
To generate only the command script on Windows or macOS:

```bash
python3 scripts/generate-cubemx-script.py
```

This writes the ignored `cube32-script.txt` with the local path to
`ELEC3300-Project.ioc`; the generator works on Windows and macOS.

UART Communication:

`printf` uses polling on UART4 with a 100 ms timeout per write. UART errors
are returned to the C library. Log from task context or startup with interrupts
enabled; keep logging out of interrupts and audio refill paths.

```bash
# MacOS/Linux
picocom -b 115200 /dev/cu.usbserial-1130
```

Flashing the firmware:

```bash
# MacOS/Linux
# -v = verbose, -rst = reset after flashing
STM32_Programmer_CLI -c port=SWD -w build/Debug/ELEC3300-Project.elf -v -rst
```

`STM32_Programmer_CLI` is the command-line tool shipped with
STM32CubeProgrammer. It is intended for local flashing with an attached
ST-LINK; GitHub Actions only builds and validates the firmware artifacts.
