#ifndef AUDIO_SPECTRUM_H
#define AUDIO_SPECTRUM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define AUDIO_SPECTRUM_BAR_COUNT 32U
#define AUDIO_SPECTRUM_MAX_HEIGHT 144U

typedef struct {
  uint8_t heights[AUDIO_SPECTRUM_BAR_COUNT];
  uint32_t sample_rate;
  uint32_t fft_cycles;
} audio_spectrum_frame_t;

/* Create the spectrum queue and initialize CMSIS-DSP. Call once before tasks.
 */
bool audio_spectrum_init(void);

/* Audio task only. Analyze the newest 1024 frames of interleaved stereo PCM. */
void audio_spectrum_update(const int16_t *pcm, size_t frames,
                           uint32_t sample_rate);

/* UI task only. Copy the newest complete frame, discarding superseded ones. */
bool audio_spectrum_read(audio_spectrum_frame_t *frame);

#endif
