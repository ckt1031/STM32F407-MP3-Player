# ELEC3300 Project (Group 32)

STM32F407ZG MP3-player firmware with an ESP32-S3 BLE controller. The STM32
firmware uses FreeRTOS, HAL, FatFs, minimp3, BlueKitchen BTstack, and a native
immediate-mode ILI9341 UI. The ESP32-S3 runs controller-only HCI firmware.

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
cmake --preset Debug
cmake --build --preset Debug
```

BlueKitchen BTstack is licensed for personal, non-commercial use; commercial
products require a BlueKitchen license.

Connect ST-LINK to PA13 (SWDIO), PA14 (SWCLK), GND, and the 3.3 V target
reference. Use STM32CubeProgrammer in SWD mode to flash
`build/Debug/ELEC3300-Project.elf`, then reset the board. Use the `Release`
preset for release builds. The ELF output is in `build/<preset>/`.

`printf` output uses USART1 at 115200 baud, 8-N-1. Connect PA9 (TX) to the RX
input of a 3.3 V USB-to-TTL adapter and connect grounds, then open its serial
port. Logging uses a bounded queue and interrupt-driven transmission; output is
discarded before initialization or when the queue fills. The existing carrier
debug UART connector is wired to PA0/PA1, not USART1; use a PA9 connection.

Host checks for audio DSP and native music navigation:

```sh
./tests/audio/run.sh
./tests/native_ui/run.sh
```

## ESP32-S3 HCI UART controller

Connect the ESP32-S3's native USB port and run with ESP-IDF 6.1.1:

```sh
cd controller_hci_uart
eim shell
idf.py set-target esp32s3
idf.py build
idf.py -p /dev/cu.usbmodemXXXX flash
```

Replace `/dev/cu.usbmodemXXXX` with the device's port. The local
`controller_hci_uart/` directory is ignored by Git.

## Native UI

The `Debug` and `Release` presets build the native UI directly against the
ILI9341 and XPT2046 drivers, with no GUI framework or LVGL dependency. The
Home screen routes to Music Player, SD Info, STM32 Info, Bluetooth Test,
Hardware Test, and Touch Test. Tap a tile to open it and tap **Back** to
return.

Hold **Speed** on Home to toggle encoder navigation mode. Turn the encoder to
move the Home focus outline and press **Play** to open the selected tile.
Touch remains active in both modes.

## Touchscreen coordinate test

The home screen opens on startup. Open **Touch Test** to see raw and
median-filtered controller readings, pixel X/Y,
pressed/released status, and touch IRQ state. Each axis discards one settling
conversion, then takes the median of five. Raw X increases from right to left
and raw Y increases downward, so X is inverted while Y is used directly to match
the mounted panel. Calibration limits remain 200–3900. Direction and filtering
apply to all screens; the red dot exists only on the test screen. The dot stays
after release and moves on the next touch; resetting clears it.

The back arrow returns to the home screen.

## Hardware test

Open **Hardware Test** to view button and encoder input. The **MAX speaker**
switch controls the MAX98357A through `SD_MODE`: off drives PD12 low and mutes
the speaker while the PCM5102A headphone output continues.

## Bluetooth test

Open **Bluetooth Test** to see the HCI state, local address, cumulative UART
error and overrun counts, and up to four simultaneous BLE links. Each device
card shows the peer address, connection handle, and that client's Status and
Track Changed subscriptions. Tap a card to force notifications to that client;
**DISC** drops only that device. Advertising is off at startup. Press **ADV**
to start advertising while a connection slot is free; the button changes to
**FULL** when all four are in use.
Player commands from any connected client affect the shared player state.

## Control modes

Hold the physical **Speed** button for two seconds on the home screen to switch
between Music controls and UI navigation. A message confirms the new mode;
the device starts in Music controls mode. Touch remains available in both.

On the player screen, the encoder adjusts volume and the physical **Play**,
**Previous**, **Next**, and **Speed** buttons keep their player functions.
The on-screen controls provide the same playback, speed, filter, EQ, and
navigation actions through touch.

## Music playback

Insert a FAT32 SD card before boot. Put **44.1 or 48 kHz mono or stereo MP3**
files with a `.mp3` extension in its `music` directory. Open **Music Player**
and tap a filename to start it. The library shows four files per page; names
are shortened visually, but playback uses the complete filename.

Use **Play/Pause** to pause and resume. After a track finishes, **Play** starts
it again. The volume slider sets linear volume from 0 to 100%, starting at 50%.
The physical Play button and encoder control playback and volume in Music
controls mode. Volume affects both speaker
and headphone outputs. The back arrow stops playback and returns to the list.
The sine-wave test has been removed to free memory for streaming.

Use the physical **Speed** button or the on-screen **Speed** button to cycle
through 0.75x, 1.0x, and 1.25x playback. The setting remains active between
tracks. PCM is resampled with linear interpolation, so changing speed also
changes pitch; 0.75x expands the stream with interpolated samples and 1.25x
compresses it.
Changes apply to newly prepared DMA halves.

The player screen's **Filter** button cycles bypass, 4 kHz low-pass, and 200 Hz
high-pass modes. **EQ** opens touch-adjustable bass, mid, and treble bars from
-12 to +12 dB, with **Reset flat** clearing all three bands. Filter and EQ
settings remain active between tracks and also apply to newly prepared DMA
halves. Large boosts can clip the 16-bit PCM output.

The player accepts 44.1 and 48 kHz mono and stereo. Mono samples are
duplicated into both 16-bit I2S channels; stereo preserves the original
left/right channels. The I2S rate is selected for each track before starting
DMA. The existing CubeMX clock produces approximately 44.118 kHz or 48.165
kHz; see [STM32 configuration](docs/CONFIG.md). Convert source audio with:

```sh
ffmpeg -i input.flac -map 0:a:0 -map_metadata -1 \
  -c:a libmp3lame -ar 48000 -ac 2 -b:a 128k track.mp3
```

Use `-ac 1` instead for mono. Existing 44.1 or 48 kHz mono or stereo MP3 files
can be copied directly without conversion. Copy `track.mp3` to `/music/` on
the card. Insert or remove the card with power off. After an SD transfer
error, restart before trying again. Playback errors appear on screen; format
and refill failures also print console diagnostics.

[Playback structure, memory budget, tests, and board checks](docs/MUSIC.md).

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
