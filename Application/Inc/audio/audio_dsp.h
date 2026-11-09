#ifndef AUDIO_DSP_H
#define AUDIO_DSP_H

#include "audio/audio.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Four direct-form II transposed biquads run in stereo: the selected filter
 * followed by the bass, mid, and treble EQ bands. */
typedef struct {
  float b0;
  float b1;
  float b2;
  float a1;
  float a2;
  float z1[2];
  float z2[2];
} audio_dsp_biquad_t;

typedef struct {
  audio_dsp_biquad_t stage[4];
  uint32_t sample_rate;
  audio_filter_t filter;
  audio_eq_t equalizer;
  bool configured;
} audio_dsp_t;

/* Clear all filter history and select bypass with flat EQ. */
void audio_dsp_reset(audio_dsp_t *dsp);
/* Configure filter coefficients for a 44.1 or 48 kHz stereo stream. Equal
 * settings leave the existing filter history untouched. */
void audio_dsp_configure(audio_dsp_t *dsp, uint32_t sample_rate,
                         audio_filter_t filter, audio_eq_t equalizer);
/* Filter interleaved stereo 16-bit PCM in place. */
void audio_dsp_process(audio_dsp_t *dsp, int16_t *samples, size_t frames);

#endif
