# ELEC3300 Project (Group 32)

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

## Configuration

The firmware loads `config.ini` from the root of the SD card at startup. The
default volume is 25% if the file or card is unavailable, or the value is
invalid. For example:

```ini
[audio]
volume=25
```

Volume accepts values from 0 to 100. Encoder changes are saved immediately.
The config module uses minIni to preserve other INI entries when saving volume.
The audio DMA callback reads the current value from the config module's shared
instance.

Build locally:

```bash
cmake --preset Debug
cmake --build --preset Debug
```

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
