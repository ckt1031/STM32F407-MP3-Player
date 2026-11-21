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

The default XPT2046 touch orientation matches the current board. For a panel
that needs the reversed mapping at startup, enable the cache option when
configuring:

```sh
cmake --preset Debug -DXPT2046_REVERSED_DEFAULT=ON
cmake --build --preset Debug
```

Physical music controls work on every screen. Play pauses or resumes the
selected track, Speed cycles playback speed from 0.5x to 2.0x, Previous/Next
change tracks, and the encoder adjusts volume. Select a track first to use
playback and track changes. Opening Music Player again shows the current track
and settings.

Connect ST-LINK to PA13 (SWDIO), PA14 (SWCLK), GND, and the 3.3 V target
reference.

## Host tests

Run the Unity C suites and Node.js web BLE tests on macOS or Linux with a native
C compiler, CMake 3.22+, Ninja, Python 3, FFmpeg, and Node.js 24. The first
configure fetches pinned Unity and minimp3 sources.

```sh
cmake -S tests -B build/host-tests -G Ninja
cmake --build build/host-tests --parallel
ctest --test-dir build/host-tests --output-on-failure
```

Configure with `-DHOST_TEST_SANITIZERS=ON` to enable AddressSanitizer and
UndefinedBehaviorSanitizer. Run a single suite with `ctest --test-dir
build/host-tests -R audio_stream --output-on-failure`. CTest generates the MP3
fixtures when the audio-stream suite runs.

## ESP32-S3 HCI UART controller

The ESP32-S3 runs ESP-IDF's `controller_hci_uart_esp32c3_and_esp32s3` example.
It provides the radio and the controller; BlueKitchen BTstack on the STM32 is
the host. Both ends must use the same baud rate and flow-control setting, or
the link stays silent.

### HCI link

| Item | STM32F407 | ESP32-S3 |
| --- | --- | --- |
| Baud rate | 921600, `huart2.Init.BaudRate` from `ELEC3300-Project.ioc` | `CONFIG_EXAMPLE_HCI_UART_BAUDRATE` |
| Format | 8 data bits, no parity, one stop bit | 8-N-1 |
| Flow control | `UART_HWCONTROL_RTS_CTS` | `CONFIG_EXAMPLE_HCI_UART_FLOW_CTRL_ENABLE=y` |

| Signal | STM32 | ESP32-S3 | Direction |
| --- | --- | --- | --- |
| HCI TX | PA2 / `USART2_TX` | GPIO44 / U1RXD | STM32 → ESP32 |
| HCI RX | PA3 / `USART2_RX` | GPIO43 / U0TXD | ESP32 → STM32 |
| HCI RTS | PA1 / `USART2_RTS` | GPIO7 / CTS | STM32 → ESP32 |
| HCI CTS | PA0 / `USART2_CTS` | GPIO6 / RTS | ESP32 → STM32 |

RTS and CTS cross over: the STM32's RTS output drives the ESP32's CTS input,
and the ESP32's RTS output drives `USART2_CTS`. GPIO6 and GPIO7 are free on the
DevKitC-1: they are not strapping, flash, PSRAM, or USB pins.

The carrier PCB does not route PA0/PA1 or ESP32 GPIO6/GPIO7; the schematic-only
J7 debug connector is not fitted. Run two jumper wires between the modules:
U1 pad 25 (PA0) to J1 pin 6 (GPIO6), and U1 pad 34 (PA1) to J1 pin 7 (GPIO7).
Keep the common ground. USART2 stops transmitting while CTS is deasserted, so
do not leave PA0 floating; either fit the wire or disable flow control on both
ends.

### STM32 configuration

- In `ELEC3300-Project.ioc`, USART2 is asynchronous, 8-N-1, 921600 baud, with
  hardware flow control **RTS and CTS**. CubeMX assigns PA0 to `USART2_CTS`
  and PA1 to `USART2_RTS`.
- In `Application/Src/ble/ble_host.c`, BTstack must use the same rate:
  `.baudrate_init = 921600`, `.baudrate_main = 921600`, `.flowcontrol = 1`.
  BTstack's `flowcontrol` field documents the link; the RTSE/CTSE bits come
  from the CubeMX `HwFlowCtl` value applied by `HAL_UART_Init()`. This port's
  `hal_uart_dma_set_baud()` only accepts the baud already in
  `huart2.Init.BaudRate`, so a mismatch is ignored and the link does not come
  up.

### ESP32-S3 build

Connect the ESP32-S3 over USB and run with ESP-IDF:

```sh
# Make sure you have eim CLI tools installed and ESP-IDF set up.
eim install -t esp32s3 # Install ESP32-S3 toolchain
eim shell              # Enter ESP-IDF shell

# Copy the ESP32-S3 HCI UART example to a clean local directory.
cp -R "$IDF_PATH/examples/bluetooth/hci/controller_hci_uart_esp32c3_and_esp32s3" ./esp-hci-s3
python scripts/configure-esp-hci-s3.py
cd esp-hci-s3
idf.py build
idf.py flash
```

The script applies these settings.

- `main/main.c`
  - TX on GPIO43 and RX on GPIO44
  - RTS on GPIO6 and CTS on GPIO7
- `sdkconfig`
  - ESP32-S3 target
  - 921600 baud with RTS/CTS flow control
  - Performance optimization (`-O2`)
  - 240 MHz CPU frequency
  - Console output disabled

The build fills in the remaining settings from ESP-IDF and the example's
`sdkconfig.defaults`.

If the ignored `esp-hci-s3/` directory already contains the example, skip the
copy and run the script on the existing directory. To configure a copy elsewhere,
pass its path to the script.

The ESP32-S3 ROM prints boot text on GPIO43 at reset. The H4 transport discards
bytes that are not a valid packet type and resynchronises.

## Documentation

- [Hardware and pin assignments](docs/PINS.md)
- [STM32 configuration](docs/CONFIG.md)
- [Music DSP equations and response plots](docs/DSP.md)
- [ESP32-S3 HCI controller and BLE profile](<docs/ESP32 UART and BLE.md>)
- [Carrier PCB and assembly](KiCAD/ELEC3300-Project-PCB/README.md)
- [Project documentation index](docs/README.md)

### Web Bluetooth controller

- Open [demo.html](demo.html) using a Web Bluetooth compatible browser.
- iOS/macOS Safari is NOT supported.

## License and Acknowledgements

BlueKitchen BTstack is licensed for **personal, non-commercial use**.
