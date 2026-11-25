# ELEC3300 Project (Group 32)

STM32F407ZG MP3-player firmware with a 240 × 320 ILI9341 touch UI, SD-card
audio, DSP, and BLE remote control. The STM32 runs FreeRTOS, FatFs, minimp3,
and BlueKitchen BTstack; an ESP32-S3 supplies the BLE controller over HCI UART.

## Features

- 240 × 320 ILI9341 touch UI for library browsing and playback.
- MP3 playback from a FAT32 SD card at 44.1 or 48 kHz, mono or stereo.
- Playback speed from 0.5x to 2.0x, with low-pass/high-pass filters and a
  3-band EQ.
- ARM CMSIS-DSP 1024-point FFT spectrum view on the LCD.
- Touch, physical button, and rotary-encoder controls.
- BLE remote control from a Web Bluetooth-compatible browser.
- 16-bit stereo I2S output to the speaker and headphones.

## Build and flash

Requirements: CMake 3.22+, Ninja, the ARM GNU toolchain, and
[STM32CubeProgrammer](https://www.st.com/en/development-tools/stm32cubeprog.html).
The first configure downloads the pinned minimp3 and BlueKitchen BTstack
sources.

```sh
cmake --preset Debug
cmake --build --preset Debug

# or
cmake --preset Release
cmake --build --preset Release
```

Build outputs go to `build/<preset>/`. The default XPT2046 touch orientation
matches the current board; for a panel with reversed axes, configure with
`-DXPT2046_REVERSED_DEFAULT=ON`. See [STM32 configuration](docs/CONFIG.md).

Connect ST-LINK to PA13 (SWDIO), PA14 (SWCLK), GND, and the 3.3 V target
reference.

## Controls

These controls work on every screen. The music library is the root screen;
select a track to open the player, and use Back to return. Play pauses or
resumes, Speed cycles from 0.5x to 2.0x, Previous/Next change tracks, and the
encoder adjusts volume. SET on the library or player opens settings for the
equalizer, spectrum, music files, a BLE page with the current address and a
disconnect control, and a GUI test page showing RGB565 color bars, the live
touch IRQ level, and touch coordinates.

## Host tests

The Unity suites run on macOS or Linux with a native C compiler, CMake 3.22+,
Ninja, Python 3, and FFmpeg.

```sh
cmake -S tests -B build/host-tests -G Ninja
cmake --build build/host-tests --parallel
ctest --test-dir build/host-tests --output-on-failure
```

Add `-DHOST_TEST_SANITIZERS=ON` when configuring to enable AddressSanitizer
and UndefinedBehaviorSanitizer. Run one suite with
`ctest --test-dir build/host-tests -R audio_stream --output-on-failure`. CTest
generates the MP3 fixtures when the audio-stream suite runs.

## BLE remote

The STM32 is the BLE host and the ESP32-S3 runs Espressif's HCI UART
controller firmware. The link uses 921600 baud, 8-N-1, and RTS/CTS flow
control. Wiring, controller flashing, and the GATT player-control profile are
documented in
[ESP32-S3 HCI controller and BLE profile](<docs/ESP32 UART and BLE.md>).

[demo.html](demo.html) is a Web Bluetooth controller for compatible browsers;
iOS and macOS Safari are not supported.

## Repository layout

```text
Application/          STM32 application code and public headers
Core/                 Startup and CubeMX peripheral initialization
docs/                 Hardware, configuration, BLE, and DSP documentation
tests/                Host Unity test suites
esp-hci-s3/           Local ESP32-S3 controller firmware copy (ignored)
CMakeLists.txt        Root firmware build definition
ELEC3300-Project.ioc  CubeMX hardware configuration
```

## Documentation

- [Project documentation index](docs/README.md)
- [Hardware and pin assignments](docs/PINS.md)
- [STM32 configuration](docs/CONFIG.md)
- [Music playback](docs/MUSIC.md)
- [Music DSP equations and response plots](docs/DSP.md)
- [ESP32-S3 HCI controller and BLE profile](<docs/ESP32 UART and BLE.md>)
- [Carrier PCB and assembly](KiCAD/ELEC3300-Project-PCB/README.md)

## License and acknowledgements

BlueKitchen BTstack is licensed for **personal, non-commercial use**.
