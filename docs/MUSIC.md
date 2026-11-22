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

Build and flash the Release firmware with timing enabled.

```sh
cmake --preset Release -DAUDIO_BENCHMARK=ON -DUI_TOUCH_PERIOD_MS=20
cmake --build --preset Release
```

Capture USART1 at 115200 baud, 8N1. Connect PA9 to the RX pin of a
3.3 V USB-to-UART adapter and connect ground. Play an MP3 from the SD card.
The firmware keeps timing samples in RAM as histograms and sends one
`AB BEGIN` through `AB END` block when playback ends, you select another
track, or playback stops with an error. Capture the full block. Pause keeps
the current run open.

1. Play a 48 kHz stereo track at 1.0x with the filter bypassed and EQ at
   0/0/0 dB. Leave the controls alone after playback starts.
2. Replay the same file with bass, mid, and treble set to +3 dB. Replay it
   again at 2.0x with those same EQ settings.
3. Repeat the 2.0x run while paging through the library and sending BLE
   volume commands. Note the SD card model and the actions you took.
4. To compare touch timeouts, repeat the same workload with
   `-DUI_TOUCH_PERIOD_MS=10` and `-DUI_TOUCH_PERIOD_MS=40`.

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

For the regular firmware, reconfigure with `-DAUDIO_BENCHMARK=OFF` and
`-DUI_TOUCH_PERIOD_MS=20`.
