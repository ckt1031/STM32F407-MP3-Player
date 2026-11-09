#ifndef AUDIO_DSP_H
#define AUDIO_DSP_H

#include "audio/audio.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Coefficient design follows Robert Bristow-Johnson's "Audio EQ Cookbook":
 * https://www.w3.org/TR/audio-eq-cookbook/
 * The direct-form II transposed structure and state recurrence follow
 * Julius O. Smith III, "Introduction to Digital Filters with Audio
 * Applications":
 * https://ccrma.stanford.edu/~jos/filters/
 *
 * Four biquads run in stereo: the selected filter followed by the bass, mid,
 * and treble EQ bands. Coefficients are normalized by a0 before storage.
 * For each channel, one stage computes:
 *
 *   y[n]  = b0*x[n] + z1[n-1]
 *   z1[n] = b1*x[n] - a1*y[n] + z2[n-1]
 *   z2[n] = b2*x[n] - a2*y[n]
 *
 * The z1/z2 history is retained across decoder frames and DMA halves.
 */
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
  /* Coefficients are computed for 44100 or 48000 Hz. */
  uint32_t sample_rate;
  audio_filter_t filter;
  audio_eq_t equalizer;
  /* False after reset until coefficients have been computed for a rate. */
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
