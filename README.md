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

## Touchscreen coordinate test

This build boots into **Touch Coordinate Test**. It shows raw and median-filtered
controller readings, pixel X/Y, pressed/released status, and touch IRQ state.
Each axis discards one settling conversion, then takes the median of five.
X increases with raw X; Y is inverted to match the mounted panel. Calibration
limits remain 200–3900. Direction and filtering apply to all screens; the red
dot exists only on the test screen. The dot stays after release and moves on
the next touch; resetting clears it.

**Home** returns to main's menu. Scroll down to **Touch Coordinate Test** to
reopen it. Main's music browser, hardware test, firmware info, ESP32 UART test,
and sine wave test are retained. MP3 playback remains unimplemented in main.

## Music Preparation

The home screen's Music Player button lists MP3 files in the SD card's `music`
directory. It loads six tracks at a time when the page opens or the navigation
arrows are pressed. Long names are shortened on screen. The list does not start
playback.
If an SD read fails during a transfer, restart the device before trying again.

The current firmware initializes the minimp3 decoder but does not yet implement
music playback. The home screen's Sine Wave Test page plays a low-level,
approximately 1 kHz tone on both channels. Use the on-screen control or the
physical Play button to pause or resume it; leaving the page stops playback.
Adjust its linear volume from 0 to 100% using the slider or rotary encoder;
100% is the original low-level test tone.
The physical Speed button and on-screen speed control cycle through 0.75x,
1.0x, and 1.25x; for this sine test, speed changes the tone's pitch.
The on-screen speaker control mutes or enables the MAX98357A through SD_MODE;
the PCM5102A headphone output continues while the speaker is muted.
The test generates PCM and passes it to `audio_output`, which repeats a
caller-owned stereo buffer through I2S DMA. Future MP3 playback will need a
streaming buffer handoff to feed successive decoded blocks.
The target audio path is 48 kHz, 16-bit stereo I2S, so encode music
at 48 kHz to avoid adding a resampler. The current CubeMX clock configuration
reports an actual I2S frame rate of approximately 48.165 kHz; see
[STM32 configuration](docs/CONFIG.md). A 128 kbit/s stereo CBR stream is a
practical quality, storage, and read-ahead balance for this board.

Convert any FFmpeg-readable source to the target format:

```sh
ffmpeg -i input.flac -map 0:a:0 -map_metadata 0 \
  -c:a libmp3lame -ar 48000 -ac 2 -b:a 128k \
  track.mp3
```

`-map 0:a:0` selects only the first audio stream, excluding artwork and video
streams, while `-map_metadata 0` keeps track tags for the UI. If the source is
already a 48 kHz stereo MP3, remux it instead of re-encoding to avoid generation
loss:

```sh
ffmpeg -i input.mp3 -map 0:a:0 -map_metadata 0 -c:a copy track.mp3
```

Copy the resulting files to a FAT32-formatted SD card.

## Documentation

- [Hardware and pin assignments](docs/PINS.md)
- [STM32 configuration](docs/CONFIG.md)
- [ESP32-S3 firmware, commands, and flashing](ESP32-S3/README.md)
- [BLE profile](docs/GATT.md)
- [PCB assembly](docs/PCB_ASSEMBLY.md)
- [Project documentation index](docs/README.md)
