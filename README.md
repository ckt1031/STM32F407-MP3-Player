# ELEC3300 Project (Group 32)

## LCD SD text display

The firmware uses LVGL 9's ILI9341 driver to show the first 500 bytes of
`test.txt` from the root of a FAT16/FAT32 SD card on a 240 x 320 SPI display.
Text wraps within the screen width. Mount or file errors appear on the LCD and
UART. Connect the LCD as follows:

| LCD pin | STM32 pin |
| --- | --- |
| VCC, GND | 3.3 V, GND |
| SCK, MOSI | PA5 (SPI1 SCK), PA7 (SPI1 MOSI) |
| CS, DC, RESET | PB0, PB1, PB10 |
| LED / BL | 3.3 V (if the module supports direct 3.3 V backlight power) |

The SD card uses 1-bit SDIO: CLK on PC12, CMD on PD2, and D0 on PC8,
plus 3.3 V and ground. If an SD error occurs, the display and UART show the
FatFs stage/code and HAL SD error code.

The current CubeMX project already configures SPI1 as an 8-bit mode 0 master
with software NSS and a `/8` prescaler. At the current 16 MHz clock, this is
2 MHz SPI. PB0, PB1, and PB10 are already GPIO outputs. No additional CubeMX
configuration is needed for this display test. SPI1 MISO (PA6) is configured
but does not need to be connected to the LCD. If your actual wiring differs,
update the pin definitions in `Core/Src/lcd.c` and the CubeMX `.ioc` file
together. The backlight must be powered separately if the module does not
connect it internally.

The transfer is blocking and uses a 20-line (9.6 KB) draw buffer. There is
no touch input or DMA in this test.

Application code lives in `Core/Src/app.c`: it starts LVGL, reads the SD file,
creates the label, and services LVGL in the main loop. `Core/Src/lcd.c`
contains the SPI display adapter. CubeMX-generated `main.c` only calls
`app_init()` and `app_process()`
inside its user sections, so regenerating it keeps the application code.
This follows LVGL's [porting overview](https://lvgl.io/docs/open/getting_started/porting);
the built-in ILI9341 driver supplies the flush callback.

## Basic Commands

The GitHub Actions workflow builds both Debug and Release firmware with the
ARM GNU toolchain (`arm-none-eabi-gcc`) using the checked-in CMake presets.
Each build produces an ELF, Intel HEX, and raw binary image.

On the first configure, CMake downloads pinned revisions of LVGL, ST's FatFS
middleware, and minimp3 into the build directory's `_deps` folder. The
dependency sources are not copied into this repository.

minimp3 is an MP3 decoder for playback; it is not an MP3 encoder. If the
application must encode microphone/PCM data to MP3, a separate encoder is
still required.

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
