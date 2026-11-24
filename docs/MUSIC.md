# Music playback

The player streams MP3 files from a FAT32 SD card to the speaker and headphone
outputs.

| Feature | Support |
| --- | --- |
| Files | 44.1 or 48 kHz, mono or stereo, Layer III MP3 |
| Playback speed | 0.5x, 0.75x, 1.0x, 1.25x, 1.5x, 2.0x; speed changes also change pitch |
| Tone controls | Bypass, 4 kHz low-pass, 200 Hz high-pass |
| EQ | Bass, mid, and treble, independently -12 to +12 dB |
| Output | 16-bit stereo I2S |

Volume, speed, filter, and EQ settings persist between tracks. Changes can take
roughly 100–160 ms to reach the output. Pause preserves the playback position.

A playback or SD error stops playback. An SD error disables card access until
restart. A failed SD read can block the Audio task for up to 30 seconds.

For filter and EQ design details, see [DSP equations and response plots](DSP.md).
Peripheral configuration is documented in [CONFIG.md](CONFIG.md).

## Playback benchmark

### Automatic suite

Copy these stereo MP3s to the SD card's `music/` directory.

| Sample rate | Filename |
| --- | --- |
| 44.1 kHz | `Wiz Khalifa - See You Again.mp3` |
| 48 kHz | `Stardew Valley OST - Stardew Valley Overture.mp3` |

The suite starts at boot and runs 32 isolated 45-second cases at 50% PCM volume. Each sample rate is tested at 0.5×, 1.0×, 1.5×, and 2.0× with the high-pass filter and flat EQ, bypass and flat EQ, bypass and EQ at +6/−6/+12 dB, and the high-pass filter with the same EQ. Low-pass is omitted because it uses the same filter workload as high-pass. No setting changes during a case, and the suite does not use BLE.

Each case starts at the beginning of the track and rewinds as needed with DMA running. PD12 holds the MAX98357A in shutdown while I2S2 DMA streams to the PCM5102A headphone output. SDIO uses PLL48CLK at 48 MHz; with `ClockDiv=0` and bypass disabled, `SDIO_CK` is 24 MHz.

Start capture before flashing or resetting the board. On macOS, set `port` to the 3.3 V USB-to-UART adapter connected to PA9 (TX) and ground.

```sh
port=/dev/cu.usbserial-1130
{
  stty 115200 raw -echo cs8 -parenb -cstopb &&
    awk '{ sub(/\r$/, ""); print; fflush() } /^AB SUITE END / { exit }'
} < "$port" | tee benchmark/benchmark_result-sdio24.log
```

Flash from another terminal with `mise run flash-benchmark`. The suite takes about 24 minutes of playback plus startup and reporting. The header records `sdio_clock_div=0` and `sdio_clock_hz=24000000`. Each `AB CASE BEGIN` identifies the track, filter/EQ profile, expected sample rate, and target time. The `AB BEGIN` through `AB END` block contains the observed settings and timing metrics.

A case passes when it reaches the target time, applies the requested speed, filter, and EQ throughout, records a refill for every serviced DMA completion, has no DMA or refill faults or copy boundary crossings, and stops cleanly. The suite continues after a case fails, and capture exits at `AB SUITE END`.

Verify the complete log and extract a CSV for plotting:

```sh
python3 benchmark/verify_playback.py benchmark/benchmark_result-sdio24.log \
  --csv benchmark/benchmark_result-sdio24.csv
```

### Full-system integration

Use two playable MP3s with enough time for the workload. Start USART1 capture before flashing. On macOS, set `port` to the adapter connected to PA9.

```sh
port=/dev/cu.usbserial-1130
{
  stty 115200 raw -echo cs8 -parenb -cstopb &&
    LC_ALL=C awk '{ sub(/\r$/, ""); print; fflush() } /^AB END$/ && ++reports == 2 { exit }'
} < "$port" | tee benchmark/integration-uart.log
```

In another terminal, flash the test image and run the BLE client from the library screen.

```sh
mise run flash-integration
set -o pipefail
uv run --project benchmark python -u benchmark/test_integration.py |
  tee benchmark/integration-ble.log
```

The script selects a library row, taps the player and EQ controls, checks applied state through BLE notifications, and changes volume and the GUI filter during playback on two tracks. Use `--row 2` to start at the second row or `--seconds 30` for a longer workload per track. It ends playback measurements by switching tracks, then leaves the player paused. Check the two complete UART reports for refill or DMA faults.

The integration build keeps the speaker off. Its test-only BLE tap command sends display coordinates to the real UI handlers and exercises LCD drawing on the board. Physical touches are needed to check the XPT2046 sensor, calibration, and pen interrupt.

For a matched comparison, reset to the library and change the capture command to stop at five UART reports. Use a separate log for the comparison.

```sh
uv run --project benchmark python -u benchmark/test_integration.py --compare-load --seconds 30 |
  tee benchmark/integration-load-ble.log
```

The first UART report is warm-up. The next four follow the phase order printed by the client. Each track gets one idle run and one loaded run from the beginning at 1.5×, 50% volume, HPF, and +6/−6/+12 dB EQ. BLE remains connected for both runs. The loaded run adds volume writes, status reads, and taps that open and close the EQ screen while all audio settings stay fixed.

For one continuous worst-case soak, capture until the client exits instead of stopping at a fixed report count.

```sh
port=/dev/cu.usbserial-1130
{
  stty 115200 raw -echo cs8 -parenb -cstopb &&
    LC_ALL=C awk '{ sub(/\r$/, ""); print; fflush() }'
} < "$port" | tee benchmark/integration-soak-uart.log
```

```sh
mise run flash-integration
set -o pipefail
uv run --project benchmark python -u benchmark/test_integration.py \
  --soak --seconds 180 --row 1 \
  --track 'Stardew Valley OST - Stardew Valley Overture.mp3' |
  tee benchmark/integration-soak-ble.log
```

The soak holds 48 kHz, 2.0×, HPF, and +6/−6/+12 dB EQ. It alternates BLE volume between 25% and 50% every 250 ms, and every fourth write taps EQ, Bass +, Bass −, and Back through the real UI handlers. The integration image rewinds the open track at EOF with DMA running so the requested duration remains continuous. Stop the UART capture after the client exits; the last Stardew report covers the soak, and the following short report covers the next track left paused.

Generate the comparison chart from the matrix, UART, and client logs:

```sh
uv run --with matplotlib python benchmark/plot_soak.py \
  benchmark/benchmark_result-sdio24.log benchmark/integration-soak-uart.log \
  benchmark/integration-soak-ble.log benchmark/soak-ble-gui.png
```

### Manual runs

Build and flash the Release firmware with timing enabled.

```sh
cmake --preset Release -DAUDIO_BENCHMARK=ON -DAUDIO_BENCHMARK_AUTORUN=OFF -DUI_TOUCH_PERIOD_MS=20
cmake --build --preset Release
```

Capture USART1 at 115200 baud, 8N1. Connect PA9 to the RX pin of a
3.3 V USB-to-UART adapter and connect ground. Play an MP3 from the SD card.
The firmware keeps timing samples in RAM as histograms and sends one
`AB BEGIN` through `AB END` block when playback ends, you select another
track, or playback stops with an error. Capture the full block. Pause keeps
the current run open.

The report identifies the track, playback settings, and touch timeout.
`control_changes` counts changes between consecutive PCM fills. Timing
starts after the two initial halves are prepared. Avoid pausing during a
timed run. The final DMA event at end of file wakes the task without
requiring a refill.

The percentile fields are histogram upper bounds in microseconds.
`dma_to_staged` measures when the PCM is ready to copy, and
`dma_to_copy_done` measures completed refills. The margin fields are DMA
halfwords remaining before the next boundary, with two halfwords per stereo
frame. A successful running refill passes the 512-halfword guard before
copying. Convert the minimum after-copy margin to time using twice the
measured I2S sample rate as the halfword rate. The PCM pipeline's
`cycles_per_output_frame` includes volume, interpolation, and filtering.
The timings include any waiting or preemption during each measured call.

Each `AB task` line reports one FreeRTOS task's CPU share for the measured
playback window and its minimum observed free stack in bytes since task
creation. The window starts after the initial audio buffers are prepared
and ends after playback cleanup, before the UART report. It includes any
time spent paused. FreeRTOS attributes interrupt time to the task running
when the interrupt occurred, so the task percentages include that time.
Include the Idle row to see how much CPU time remained available.

For the regular firmware, reconfigure with `-DAUDIO_BENCHMARK=OFF`,
`-DAUDIO_BENCHMARK_AUTORUN=OFF` and `-DUI_TOUCH_PERIOD_MS=20`.
