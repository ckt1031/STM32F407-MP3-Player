# Music playback

The player streams MP3 files from a FAT32 SD card to the speaker and headphone
outputs.

| Feature | Support |
| --- | --- |
| Files | 44.1 or 48 kHz, mono or stereo, Layer III MP3 |
| Playback speed | 0.5x, 0.75x, 1.0x, 1.25x, 1.5x, 2.0x; speed changes also change pitch |
| Tone controls | Bypass, 4 kHz low-pass, 200 Hz high-pass |
| EQ | Bass, mid, and treble, independently -12 to +12 dB |
| Spectrum | 1024-point CMSIS-DSP FFT, 32 logarithmic bars from 40 Hz to 16 kHz |
| Output | 16-bit stereo I2S |

Volume, speed, filter, and EQ settings persist between tracks. Changes can take
roughly 100–160 ms to reach the output. Pause preserves the playback position.

A playback or SD error stops playback. An SD error disables card access until
restart. A failed SD read can block the Audio task for up to 30 seconds.

For filter and EQ design details, see [DSP equations and response plots](DSP.md).
Peripheral configuration is documented in [CONFIG.md](CONFIG.md).

## On-device timing

Settings > Diagnostics > Performance shows the last one-second playback
window for MP3 decode, DSP, SD read, PCM copy, and spectrum analysis. Each
row reports cycles, milliseconds, and its share of the one-second window.
The `HALF` line reports the average time to prepare one 2304-stereo-frame
DMA half: decode, SD read, and DSP, before the PCM copy.
Timings are elapsed time for each stage, so preemption and blocking are
included. The percentage column is the average stage cycles per half divided
by the cycles available in one half (48.0 ms at 48 kHz or 52.2 ms at 44.1
kHz), not the share of the one-second window and not whole-task CPU
utilization. The page uses normal playback and does not require UART capture
or a benchmark build.
