# ELEC3300 Project (Group 32)

The firmware is a minimal FreeRTOS skeleton: one task loops with `osDelay(1)`
and performs no application work. `Application/Src` and `Application/Inc`
remain ready for new code; HAL, FatFs, LVGL, and minimp3 are retained.

## Hardware reference

- [Pin assignments and their uses](docs/PINS.md)
- [STM32CubeMX configuration](docs/CONFIG.md)

## Basic Commands

The GitHub Actions workflow builds both Debug and Release firmware with the
ARM GNU toolchain (`arm-none-eabi-gcc`) using the checked-in CMake presets.
Each build produces an ELF, Intel HEX, and raw binary image.

A separate job builds the ESP32-S3 Arduino firmware with PlatformIO and checks
its ELF and binary outputs only when files under `ESP32-S3/` change.
Run the same build locally with:

```bash
pio run --project-dir ESP32-S3
```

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

Generate a local STM32CubeMX command script from the project root:

```bash
python scripts/generate-cubemx-script.py
```

This writes the ignored `cube32-script.txt` with the local path to
`ELEC3300-Project.ioc`; the generator works on Windows and macOS.

UART Communication:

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
