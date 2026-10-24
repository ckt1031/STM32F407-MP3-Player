# ELEC3300 Project (Group 32)

STM32F407ZG audio-player firmware using FreeRTOS, HAL, FatFs, LVGL, and
minimp3, with a separate ESP32-S3-DevKitC-1 v1.1 Arduino project in `ESP32-S3/`.

The STM32 firmware initializes the MP3 decoder and TIM4 rotary encoder, then
starts three FreeRTOS tasks. `UserInterface` runs the LVGL display and shows the
player title; `Storage` and `Audio` are placeholders that currently loop with
`osDelay(1)`. File reading, playback, and control actions are not implemented.
Application code lives in `Application/Src` with public headers in
`Application/Inc`.

## Hardware reference

- [Pin assignments and their uses](docs/PINS.md)
- [STM32CubeMX configuration](docs/CONFIG.md)
- [ESP32-S3-DevKitC-1 v1.1 user guide](docs/datasheets/ESP32-S3-DevKitC-1_v1.1.pdf)

## Install

macOS with [Homebrew](https://brew.sh/):

```sh
brew install cmake ninja platformio picocom
brew install --cask gcc-arm-embedded
```

Install [STM32CubeProgrammer](https://www.st.com/en/development-tools/stm32cubeprog.html)
and add its `bin` directory to `PATH` for `STM32_Programmer_CLI`.
Other platforms need CMake 3.22+, Ninja, the ARM GNU toolchain with newlib,
[PlatformIO Core](https://docs.platformio.org/en/latest/core/installation/index.html),
and STM32CubeProgrammer. First builds download dependencies.

## Build and flash

Run from the repository root. For STM32, connect ST-LINK to PA13 (SWDIO),
PA14 (SWCLK), GND, and the board's 3.3 V target reference; power the board.

```sh
cmake --preset Debug
cmake --build --preset Debug
STM32_Programmer_CLI -c port=SWD -w build/Debug/ELEC3300-Project.elf -v -rst
```

`-v` verifies the write; `-rst` resets the MCU. Replace `Debug` with `Release`
for a release build. ELF, HEX, and BIN outputs are in `build/<preset>/`.

For ESP32-S3-DevKitC-1 v1.1, connect the native USB port (labelled **USB**)
with a data cable:

```sh
pio run --project-dir ESP32-S3
pio run --project-dir ESP32-S3 --target upload
pio device monitor --project-dir ESP32-S3 --baud 115200
```

Use `pio device list` to find ports; add `--upload-port <port>` to upload or
`--port <port>` to monitor if detection fails. If needed, hold BOOT, press and
release RESET, then release BOOT before uploading. Reset after upload to run.
The current ESP32-S3 firmware prints over USB CDC; STM32 UART communication
still requires firmware support on both MCUs (see
[wiring notes](docs/PINS.md#esp32-s3-devkitc-1-v11)).

STM32 UART4 console (PA0 TX / PA1 RX, 3.3 V USB-to-serial adapter):

```sh
picocom -b 115200 /dev/cu.usbserial-1130
```

`printf` uses polling on UART4 with a 100 ms timeout per write and returns UART
errors to the C library. Log from task context or startup with interrupts enabled;
keep logging out of interrupts and audio refill paths.

Replace the example port with your adapter's port. Exit picocom with Ctrl-A,
Ctrl-X; exit the PlatformIO monitor with Ctrl-C.

## CubeMX

To regenerate hardware configuration with STM32CubeMX on macOS:

```sh
mise run cubemx-generate
```

This generates the local command script, invokes CubeMX, and formats the generated
Core sources. Review regenerated files before keeping them. To generate only the
local command script on Windows or macOS:

```sh
python3 scripts/generate-cubemx-script.py
```

This writes the ignored `cube32-script.txt` for `ELEC3300-Project.ioc`.
