# ELEC3300 Project (Group 32)

STM32F407ZG MP3-player firmware with an ESP32-S3 BLE/UART companion module.
The STM32 firmware uses FreeRTOS, HAL, FatFs, LVGL, and minimp3. The ESP32
firmware lives in [`ESP32-S3/`](ESP32-S3/README.md).

## Repository layout

```text
ELEC3300-Project/
├── Application/          STM32 application code and public headers
├── Core/                 STM32 startup and peripheral initialization
├── ESP32-S3/             ESP32 BLE and UART firmware
├── FATFS/                SD-card filesystem integration
├── KiCAD/                Carrier PCB design files
├── docs/                 Hardware, wiring, BLE, and PCB documentation
├── Drivers/              STM32 HAL and CMSIS
├── Middlewares/          FreeRTOS, FatFs, LVGL, and minimp3
├── cmake/                Build configuration and source lists
├── scripts/              Local utility scripts
├── CMakeLists.txt        Root firmware build definition
├── CMakePresets.json     Debug and Release presets
└── ELEC3300-Project.ioc  CubeMX Hardware configuration project
```

- Start in `Application/` for STM32 behavior, `ESP32-S3/` for the wireless
module, and `docs/` for hardware and interface references. 
- CMake writes build outputs to `build/<preset>/`.

## STM32 build and flash

Requirements: CMake 3.22+, Ninja, the ARM GNU toolchain, and
[STM32CubeProgrammer](https://www.st.com/en/development-tools/stm32cubeprog.html).
Build from the repository root:

```sh
cmake --preset Debug
cmake --build --preset Debug
```

Connect ST-LINK to PA13 (SWDIO), PA14 (SWCLK), GND, and the 3.3 V target
reference. Use STM32CubeProgrammer in SWD mode to flash
`build/Debug/ELEC3300-Project.elf`, then reset the board. Use the `Release`
preset for release builds. ELF, HEX, and BIN outputs are in `build/<preset>/`.

## Documentation

- [Hardware and pin assignments](docs/PINS.md)
- [STM32 configuration](docs/CONFIG.md)
- [ESP32-S3 firmware, commands, and flashing](ESP32-S3/README.md)
- [BLE profile](docs/GATT.md)
- [PCB assembly](docs/PCB_ASSEMBLY.md)
- [Project documentation index](docs/README.md)
