#ifndef AUDIO_FILTER_H
#define AUDIO_FILTER_H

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

/* Cascade order for the stereo filter bank. */
enum {
  AUDIO_FILTER_STAGE_TONE,
  AUDIO_FILTER_STAGE_BASS,
  AUDIO_FILTER_STAGE_MID,
  AUDIO_FILTER_STAGE_TREBLE,
  AUDIO_FILTER_STAGE_COUNT,
};

typedef struct {
  float b0;
  float b1;
  float b2;
  float a1;
  float a2;
} audio_biquad_coefficients_t;

typedef struct {
  float z1;
  float z2;
} audio_biquad_history_t;

typedef struct {
  audio_biquad_coefficients_t coefficients;
  audio_biquad_history_t history[2];
  bool enabled;
} audio_filter_bank_biquad_t;

/* The Audio task owns the coefficients and history across PCM blocks.
 * A zero-initialized bank starts bypassed with flat EQ. */
typedef struct {
  audio_filter_bank_biquad_t stages[AUDIO_FILTER_STAGE_COUNT];
  uint32_t sample_rate;
  audio_filter_t filter;
  audio_eq_t equalizer;
  bool configured;
} audio_filter_bank_t;

/* Clear all filter history and select bypass with flat EQ. */
void audio_filter_bank_reset(audio_filter_bank_t *bank);
/* Configure a 44.1 or 48 kHz stereo stream. Stages that stay enabled keep
 * their history. Bypass and flat bands clear the corresponding history. */
void audio_filter_bank_configure(audio_filter_bank_t *bank,
                                 uint32_t sample_rate, audio_filter_t filter,
                                 audio_eq_t equalizer);
/* Filter interleaved stereo 16-bit PCM in place, clipping after each stage. */
void audio_filter_bank_process(audio_filter_bank_t *bank, int16_t *samples,
                               size_t frames);

#endif
