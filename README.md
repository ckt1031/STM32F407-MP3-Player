# STM32F407-MP3-Player

STM32F407ZG MP3-player firmware with a 240 × 320 ILI9341 touch UI, SD-card
audio, DSP, and BLE remote control. The STM32 runs FreeRTOS, FatFs, minimp3,
and BlueKitchen BTstack. An ESP32-S3 supplies the BLE controller over HCI UART.

Try the [Web Bluetooth remote](demo.html) in a compatible browser. iOS and
macOS Safari are not supported.

## Features

- 240 × 320 ILI9341 touch UI for library browsing and playback.
- MP3 playback from a FAT32 SD card at 44.1 or 48 kHz, mono or stereo.
- Playback speed from 0.5x to 2.0x, with low-pass/high-pass filters and a
  3-band EQ.
- ARM CMSIS-DSP 1024-point FFT spectrum view on the LCD.
- Touch, physical button, and rotary-encoder controls.
- BLE remote control from a Web Bluetooth-compatible browser.
- 16-bit stereo I2S output to the speaker and headphones.

## ELEC3300 project

Group 32 built this player for ELEC3300 and designed and fabricated an [84 × 80 mm two-layer carrier PCB](docs/PCB.md).

- We made our own PCB carrier board, no carrier capacitors, inductors and resistsors.
- Active-Low buttons are to simplify PCB routing.
- This is **version 1**, we don't have enough time and budget to design version 2, quite a lot of pins are unrouted, e.g. CTS/RTS, Speaker Gain, LCD MISO.

![Front and back renders of the ELEC3300 Group 32 carrier PCB](docs/images/pcb-preview.png)

This is photo of our final product, front and back:

<p>
  <img src="docs/images/photo-1.jpg" width="49%" alt="Front of the assembled music player with the track list, controls, and speaker" />
  <img src="docs/images/photo-2.jpg" width="49%" alt="Back of the assembled music player showing the STM32 and ESP32-S3 boards" />
</p>

### Used modules

- STM32F407ZG development board
- ESP32-S3-DevKitC-1 BLE controller
- ILI9341 LCD with XPT2046 touch controller
- EC11 rotary encoder for volume
- MAX98357A speaker amplifier
- PCM5102A DAC
- TPA6132 headphone amplifier

## Build and flash

To build, install CMake 3.22 or later, Ninja, Git, and the ARM GNU toolchain for bare-metal targets (`arm-none-eabi-gcc` with Newlib). The first configure downloads the pinned minimp3 and BlueKitchen BTstack sources.

```sh
cmake --preset Debug
cmake --build --preset Debug

# or
cmake --preset Release
cmake --build --preset Release
```

The build writes `STM32F407-MP3-Player.elf` to `build/<preset>/`. For a touch panel with reversed axes, add `-DXPT2046_REVERSED_DEFAULT=ON` to the configure command. CMake keeps fetched dependencies in `.cache/fetch-content/` unless `FETCHCONTENT_BASE_DIR` is set. See [STM32 configuration](docs/CONFIG.md).

To flash, install [STM32CubeProgrammer](https://www.st.com/en/development-tools/stm32cubeprog.html) and connect ST-LINK to PA13 (SWDIO), PA14 (SWCLK), GND, and the 3.3 V target reference. Run this command from the repository root. Use `build/Release` in the path if you built the Release preset.

```sh
STM32_Programmer_CLI -c port=SWD mode=UR -w build/Debug/STM32F407-MP3-Player.elf -v -rst
```

## Controls

Select a track from the music library to open the player. Use Back to return to the library. Play pauses or resumes playback, Speed cycles from 0.5x to 2.0x, Previous and Next change tracks, and the encoder adjusts volume. A long Next press cycles Loop Off, Loop One, and Loop All; a long Speed press toggles the speaker.

The Settings button on the library or player opens the Equalizer, FFT spectrum, BLE, GUI Test, and Performance pages. The BLE page shows the address and includes a disconnect control. GUI Test shows RGB565 color bars, the live touch interrupt level, and touch coordinates.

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

## Repository layout

```text
Application/               STM32 application code and public headers
Core/                      Startup and CubeMX peripheral initialization
demo.html                  Web Bluetooth player controller
docs/                      Hardware, configuration, BLE, and DSP documentation
tests/                     Host Unity test suites
esp-hci-s3/                Local ESP32-S3 controller firmware copy (ignored)
CMakeLists.txt             Root firmware build definition
STM32F407-MP3-Player.ioc   CubeMX hardware configuration
```

## Documentation

- [Project documentation index](docs/README.md)
- [Hardware and pin assignments](docs/PINS.md)
- [STM32 configuration](docs/CONFIG.md)
- [Music playback](docs/MUSIC.md)
- [Music DSP equations and filter response](docs/DSP.md)
- [ESP32-S3 HCI controller and BLE profile](<docs/ESP32 UART and BLE.md>)
- [Carrier PCB and assembly](KiCAD/STM32F407-MP3-Player-PCB/README.md)

## License and acknowledgements

The original project code is licensed under the [MIT License](LICENSE). Third-party components keep their own terms; see the [third-party notices](THIRD_PARTY_NOTICES.md).

The firmware links BlueKitchen BTstack v1.8.3, which is licensed for **personal, non-commercial use**. See the [BTstack license](https://github.com/bluekitchen/btstack/blob/v1.8.3/LICENSE).

The carrier PCB uses an adapted Espressif symbol and footprint. See the [PCB library attribution](KiCAD/STM32F407-MP3-Player-PCB/README.md#library-attribution).
