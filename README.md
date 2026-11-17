# ELEC3300 Project (Group 32)

- STM32F407ZG MP3-player firmware with an ESP32-S3 BLE controller.
- The STM32 firmware uses FreeRTOS, HAL, FatFs, minimp3, BlueKitchen BTstack, and a native
  immediate-mode ILI9341 UI.
- The ESP32-S3 runs controller-only HCI firmware.

## Repository layout

```text
ELEC3300-Project/
├── Application/          STM32 application code and public headers
├── Core/                 STM32 startup and peripheral initialization
├── FATFS/                SD-card filesystem integration
├── KiCAD/                Carrier PCB design files
├── docs/                 Hardware, wiring, BLE, and PCB documentation
├── Drivers/              STM32 HAL and CMSIS
├── Middlewares/          FreeRTOS, FatFs, and minimp3
├── cmake/                Build configuration and source lists
├── scripts/              Local utility scripts
├── CMakeLists.txt        Root firmware build definition
├── CMakePresets.json     Debug and Release presets
└── ELEC3300-Project.ioc  CubeMX Hardware configuration project
```

- Start in `Application/` for STM32 behavior and `docs/` for the wireless
  interface.
- CMake writes build outputs to `build/<preset>/`.

## STM32 build and flash

Requirements: CMake 3.22+, Ninja, the ARM GNU toolchain, and
[STM32CubeProgrammer](https://www.st.com/en/development-tools/stm32cubeprog.html).

The first configure downloads the pinned minimp3 and BlueKitchen BTstack
sources. Build from the repository root:

```sh
# Debug
cmake --preset Debug
cmake --build --preset Debug

# Release
cmake --preset Release
cmake --build --preset Release
```

Connect ST-LINK to PA13 (SWDIO), PA14 (SWCLK), GND, and the 5V target
reference.

## ESP32-S3 HCI UART controller

Connect the ESP32-S3's native USB port and run with ESP-IDF:

```sh
# Make sure you have eim CLI tools installed and ESP-IDF set up.
eim install -t esp32s3 # Install ESP32-S3 toolchain
eim shell              # Enter ESP-IDF shell

# Copy the ESP32-S3 HCI UART example to a local directory.
cp -R "$IDF_PATH/examples/bluetooth/hci/controller_hci_uart_esp32c3_and_esp32s3" ./esp-hci-s3
cd esp-hci-s3

# Modify configuration.
idf.py set-target esp32s3
idf.py menuconfig # Set UART pins to match STM32 TX/RX
```

Modify these configuration options in `menuconfig`:

1. Example Configuration → UART Baudrate for HCI: `115200`
2. Example Configuration → Enable HCI UART flow control: **disabled**
3. Compiler options → Optimization level: `-O2`
4. Component config → ESP System Settings → CPU frequency: `240 MHz`
5. Component config → ESP System Settings → Channel for console output: `None`

Replace `main.c` in `./esp-hci-s3/main`:

```c
#define GPIO_UART_TXD_OUT  (43)
#define GPIO_UART_RXD_IN   (44)

#define GPIO_OUTPUT_PIN_SEL  (1ULL << GPIO_UART_TXD_OUT)
#define GPIO_INPUT_PIN_SEL   (1ULL << GPIO_UART_RXD_IN)
```

Replace `uart_set_pin` with:

```c
uart_set_pin(UART_HCI_NUM, GPIO_UART_TXD_OUT, GPIO_UART_RXD_IN,
             UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
```

Flash firmware:

```bash
idf.py build
idf.py flash
```

## Documentation

- [Hardware and pin assignments](docs/PINS.md)
- [STM32 configuration](docs/CONFIG.md)
- [Music DSP equations and response plots](docs/DSP.md)
- [ESP32-S3 HCI controller and BLE profile](<docs/ESP32 UART and BLE.md>)
- [PCB assembly](docs/PCB_ASSEMBLY.md)
- [Project documentation index](docs/README.md)

### Web Bluetooth controller

- Open [demo.html](demo.html) using a Web Bluetooth compatible browser.
- iOS/macOS Safari is NOT supported.

## License and Acknowledgements

BlueKitchen BTstack is licensed for **personal, non-commercial use**.
