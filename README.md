# STM32F407-MP3-Player

A standalone MP3 player built by ELEC3300 Group 32. Its STM32 firmware uses
FreeRTOS, FatFs, minimp3, and BlueKitchen BTstack.

## Features

- 240 × 320 ILI9341 touch UI for library browsing and playback.
- MP3 playback from a FAT32 SD card at 44.1 or 48 kHz, mono or stereo.
- Playback speed from 0.5x to 2.0x, with low-pass/high-pass filters and a
  3-band EQ.
- ARM CMSIS-DSP 1024-point FFT spectrum view on the LCD.
- Touch, physical button, and rotary-encoder controls.
- BLE remote control from a compatible browser.
- 16-bit stereo I2S output to the speaker and headphones.

## Hardware

Group 32 designed and fabricated an 84 × 80 mm two-layer carrier PCB. Version 1
uses plug-in modules and active-low buttons to simplify routing, with no discrete
resistors, capacitors, or inductors on the carrier itself. See the
[carrier PCB notes](docs/PCB.md) for as-built routing limitations.

![Front and back renders of the ELEC3300 Group 32 carrier PCB](docs/images/pcb-preview.png)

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

## Using the player

- Select a track from the library to open the player. Use **Back** to return to the library.
- **Play** pauses or resumes playback, **Speed** cycles through playback speeds,
  **Previous** and **Next** change tracks, and the encoder adjusts volume.
- Hold **Next** to cycle through Loop Off, Loop One, and Loop All. Hold **Speed** to toggle the speaker.
- **Settings** opens Equalizer, FFT Spectrum, BLE, GUI Test, and Performance.
  The BLE page shows the address and lets you disconnect. GUI Test shows RGB565
  color bars, the touch interrupt level, and live coordinates.

### Web Bluetooth

Open the [Web Bluetooth demo](demo.html) in a browser that supports Web Bluetooth.
Safari on iOS and macOS is unsupported.

The ESP32-S3 runs Espressif's HCI UART firmware and connects to the STM32 BLE host
at 921600 baud, 8-N-1, with RTS/CTS flow control. See the
[BLE setup guide](<docs/ESP32 UART and BLE.md>) for wiring, controller flashing,
and the GATT profile.

## Build and flash

To build, install CMake 3.22 or later, Ninja, Git, and the ARM GNU toolchain for bare-metal targets (`arm-none-eabi-gcc` with Newlib). The first configure downloads the pinned minimp3 and BlueKitchen BTstack sources.

```sh
cmake --preset Debug
cmake --build --preset Debug

# or
cmake --preset Release
cmake --build --preset Release
```

The build writes `STM32F407-MP3-Player.elf` to `build/<preset>/`. CMake caches
dependencies in `.cache/fetch-content/` unless `FETCHCONTENT_BASE_DIR` is set.
See [STM32 configuration](docs/CONFIG.md) for options such as
`-DXPT2046_REVERSED_DEFAULT=ON` for panels with reversed touch axes.

To flash, install [STM32CubeProgrammer](https://www.st.com/en/development-tools/stm32cubeprog.html) and connect ST-LINK to PA13 (SWDIO), PA14 (SWCLK), GND, and the 3.3 V target reference. Run this command from the repository root. Use `build/Release` in the path if you built the Release preset.

```sh
STM32_Programmer_CLI -c port=SWD mode=UR -w build/Debug/STM32F407-MP3-Player.elf -v -rst
```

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

## Repository guide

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

The [documentation index](docs/README.md) covers playback, DSP, wiring, firmware
configuration, and KiCad files.

## ELEC3300 Additional Information

This is our project final score:

| Assessment | Score |
| --- | ---: |
| Five-marker average | 36.8 / 40 |
| Middle-three-marker average (excluding the highest and lowest marks) | 36.67 / 40 |
| Final demo and presentation (higher of the two averages) | 36.8 / 40 |
| Project assessment | 48.88 / 53 |

## License and acknowledgements

The original project code is licensed under the [MIT License](LICENSE). See the
[third-party notices](THIRD_PARTY_NOTICES.md) for dependencies and their terms.

The firmware links BlueKitchen BTstack v1.8.3, which is licensed for **personal, non-commercial use**. See the [BTstack license](https://github.com/bluekitchen/btstack/blob/v1.8.3/LICENSE).

The carrier PCB uses an adapted Espressif symbol and footprint. See the [PCB library attribution](KiCAD/STM32F407-MP3-Player-PCB/README.md#library-attribution).
