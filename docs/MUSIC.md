# Music playback

The player streams MP3 files from a FAT32 SD card through minimp3 and a
16-bit stereo post-processing/DSP stage to I2S DMA.

| Feature | Support |
| --- | --- |
| Files | 44.1 or 48 kHz, mono or stereo, Layer III MP3 |
| Playback speed | 0.75x, 1.0x, 1.25x; linear interpolation changes pitch |
| Tone controls | Bypass, 4 kHz low-pass, 200 Hz high-pass |
| EQ | Bass, mid, treble, independently -12 to +12 dB |
| Output | 16-bit stereo I2S to the speaker and headphone DACs |

PCM is resampled with a Q4 phase accumulator. The filter/EQ path is a
four-stage stereo biquad cascade: a 150 Hz bass shelf, 1 kHz mid peak, and
5 kHz treble shelf follow the selected filter. Flat stages are skipped.
See [DSP equations and response plots](DSP.md) for design details.

## Signal path

1. The UI copies the selected filename into a four-command RTOS queue.
2. Storage reads up to four 512-byte SD sectors into a 2 KiB main-SRAM buffer,
   then copies compressed data into a 4 KiB CCM input window.
3. minimp3 decodes into a 4,608-byte CCM PCM buffer. The first valid frame
   selects the sample rate; rate changes within one track are rejected.
4. The post-processor duplicates mono to both channels, preserves stereo,
   applies speed, volume, filter, and EQ, and carries filter/interpolation state
   across decoder frames.
5. The Audio task fills two main-SRAM DMA halves of 2,304 stereo frames each,
   then starts a circular I2S transfer. HAL's complete transfer count is
   **9,216 halfwords**.

Each half is about 48 ms at 48 kHz or 52.2 ms at 44.1 kHz. Before playback
starts, the output module sets the I2S divider for the decoded rate without
changing the PLL. See [the clock calculations](CONFIG.md#runtime-music-sample-rates).

## Runtime behavior

- DMA half/full callbacks only queue half indices. The Audio task decodes into
  a staging buffer, verifies that DMA is reading the other half, then copies.
  A short scheduler lock protects the check/copy; interrupts stay enabled.
- The 512-sample copy margin is about 5.3 ms at 48 kHz or 5.8 ms at 44.1 kHz.
- Volume, speed, filter, and EQ changes affect newly prepared halves, so they
  can lag controls by roughly 100–160 ms. Settings persist between tracks.
- Pause stops DMA requests without losing position. EOF is padded with silence,
  and playback stops after the final half completes.
- A late refill, DMA error, missing completion, or failed stop enters an error
  state. If DMA ownership is uncertain, buffers remain reserved until restart.
- An SD error disables card access until restart. A failed synchronous FatFs
  read can block the Audio task for up to the driver's 30-second timeout.

Peripheral setup remains defined by `ELEC3300-Project.ioc`. I2S2 uses DMA1
Stream 4, circular halfword transfers, and NVIC priority 5. The pinned
dependencies are FreeRTOS 10.3.1, LVGL 9.6.0, and minimp3 commit
`ea99364f61c14656440e8d77e9c233ccf3124633`.

## Code map

| File | Responsibility |
| --- | --- |
| `Application/Src/gui/pages/gui_music.c` | Library, playback controls, filter/EQ UI |
| `Application/Src/audio/audio.c` | Audio task, commands, decoder, EOF, diagnostics |
| `Application/Src/audio/audio_postprocess.c` | Stereo conversion, speed, volume, DSP hook |
| `Application/Src/audio/audio_dsp.c` | Biquad filter and EQ cascade |
| `Application/Src/audio/audio_output.c` | I2S DMA start/stop/pause and half ownership |
| `Application/Src/storage.c` | File access, SD buffering, library scans |
| `Application/Src/audio/minimp3.c` | Pinned MP3 decoder, built with `-O3` |

Public ownership and control contracts are in `Application/Inc/`.

## Memory

There is no allocation per decoded frame or DMA half, and the FreeRTOS heap
remains **65,536 B**. These figures include that heap once. Debug reflects the
current build; Release is from the previous measurement.

| Region | Debug | Release | Capacity |
| --- | ---: | ---: | ---: |
| Main SRAM | 124,184 B | 124,176 B | 131,072 B |
| CCM | 64,528 B | 64,528 B | 65,536 B |
| Flash | 674,592 B | 621,100 B | 1,048,576 B |

| Region | Main allocations |
| --- | --- |
| Main SRAM | I2S PCM 18,432 B; staging 9,216 B; SD read buffer 2,048 B; DSP/postprocess state 192 B |
| CCM | LVGL pool 49,152 B; decoder 6,668 B; compressed input 4,096 B; decoded PCM 4,608 B |

CCM has only 1,008 B unassigned, so further static additions require a new map
review. DMA never uses CCM.

| RTOS heap use | Budget |
| --- | ---: |
| Dynamic task stacks and TCBs | 42,544 B |
| Four playback commands | 1,128 B |
| Other RTOS/middleware objects | 4,016 B |
| **Budgeted peak** | **47,688 B** |
| **Remaining** | **17,848 B** |

The Input task adds a 1,024 B stack and a 92 B TCB. With 8-byte heap
headers and alignment, these allocations consume 1,136 B. The budget retains
the existing allowances for other RTOS and middleware allocations.

The Audio stack is 24 KiB because the optimized decoder alone reports a
16,560-byte Debug frame. The UI stack is 8 KiB. Heap, stack high-water marks,
and LVGL pool use still need measurement under board load.

## Verification

Build both presets:

```sh
cmake --preset Debug
cmake --build --preset Debug
cmake --preset Release
cmake --build --preset Release
```

Run the host tests after configuring Debug:

```sh
./tests/audio/run.sh
```

CI runs the same script in the Debug job of the STM32 workflow.

The tests use ASan/UBSan, generated MP3 fixtures, and mocked SD/RTOS boundaries.
They cover whole-file sample comparisons, speed changes, mono/stereo and
44.1/48 kHz switching, metadata, EOF, malformed input, refill deadlines, DMA
ownership, filter response, EQ, bypass, and saturation.

Board checks still required:

- Play mono and stereo 44.1/48 kHz files, including the highest planned bitrate.
- Exercise pause/resume, replay, stop, track changes, all speeds, and every
  filter/EQ setting.
- Check speaker and headphone outputs and confirm I2S clocks/data if possible.
- Measure refill time, stack high-water marks, and both heap pools.

These hardware checks have **not** been performed by the host tests or builds.

## Refill diagnostics

A failed refill prints one line after playback stops:

```text
Audio: refill missed: total=47 SD=29 decode=17 ticks; DMA=80 q=0; stack UI=4400 Audio=6500 B
```

| Field | Meaning |
| --- | --- |
| `total`, `SD`, `decode` | Elapsed 1 ms scheduler ticks for that refill |
| `DMA` | Remaining DMA halfwords when checked |
| `q` | Queued half-completion events |
| `stack` | Minimum remaining bytes observed so far |

A low DMA count or queued completion indicates a late refill. These values do
not prove worst-case timing or stack bounds. Console writes are asynchronous
and may be dropped while the previous transfer is busy.
