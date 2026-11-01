# ELEC3300 Project (Group 32)

STM32F407ZG MP3-player firmware with an ESP32-S3 BLE/UART companion module.
The STM32 firmware uses FreeRTOS, HAL, FatFs, LVGL, and minimp3. The ESP32
firmware lives in [`ESP32-S3/`](ESP32-S3/README.md).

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
