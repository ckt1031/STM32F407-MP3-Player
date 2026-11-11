#ifndef AUDIO_PCM_PIPELINE_H
#define AUDIO_PCM_PIPELINE_H

#include "audio/audio.h"
#include "audio/audio_filter.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Streaming PCM conversion for the Audio task. Input frames are minimp3's
 * interleaved mono or stereo samples. Output is interleaved stereo. The state
 * retains one boundary sample so interpolation can cross decoder frames. */
typedef struct {
  const int16_t *frame;
  size_t frame_frames;
  int32_t position_q4;
  uint8_t channels;
  int16_t last[2];
  int16_t boundary[2];
  bool has_boundary;
  audio_filter_bank_t dsp;
} audio_pcm_pipeline_t;

/* Call while stopped, before preparing the first output half. */
void audio_pcm_pipeline_reset(audio_pcm_pipeline_t *process);
/* Configure the filter/EQ cascade for this track's sample rate. */
void audio_pcm_pipeline_configure(audio_pcm_pipeline_t *process,
                                 uint32_t sample_rate, audio_filter_t filter,
                                 audio_eq_t equalizer);
/* Call after decoding a frame, once the previous frame has been exhausted.
 * The previous frame's last sample was copied when it started, so its decoder
 * buffer may be overwritten before this call. */
void audio_pcm_pipeline_begin_frame(audio_pcm_pipeline_t *process,
                                   const int16_t *samples, size_t frames,
                                   uint8_t channels);
/* Convert up to output_frames stereo frames. Returns early when the current
 * input frame is exhausted and another decoded frame is required. At EOF,
 * end_of_stream holds the last sample for a final interpolation step. */
size_t audio_pcm_pipeline_write(audio_pcm_pipeline_t *process,
                               audio_speed_t speed, uint8_t volume,
                               int16_t *output, size_t output_frames,
                               bool end_of_stream);

#endif
