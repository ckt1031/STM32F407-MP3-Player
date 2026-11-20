#ifndef AUDIO_PCM_PIPELINE_H
#define AUDIO_PCM_PIPELINE_H

#include "audio/audio.h"
#include "audio/audio_filter.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define AUDIO_PCM_QUARTERS_PER_FRAME 4

typedef struct {
  float left;
  float right;
} audio_pcm_stereo_frame_t;

/* The Audio task feeds each block of decoded mono or stereo PCM into this
 * pipeline, which writes interleaved stereo PCM for I2S. */
typedef struct {
  const float *input;
  size_t input_frames;
  /* Relative to the current block. A negative position interpolates from
   * the last frame of the previous block to the first of the current one. */
  int32_t position_quarters;
  uint8_t channels;
  audio_pcm_stereo_frame_t last_frame;
  audio_pcm_stereo_frame_t previous_last_frame;
  audio_filter_bank_t filter_bank;
} audio_pcm_pipeline_t;

/* Call while stopped, before preparing the first output half. */
void audio_pcm_pipeline_reset(audio_pcm_pipeline_t *pipeline);
/* Configure the filter/EQ cascade for this track's sample rate. */
void audio_pcm_pipeline_configure(audio_pcm_pipeline_t *pipeline,
                                  uint32_t sample_rate, audio_filter_t filter,
                                  audio_eq_t equalizer);
/* Borrow a nonempty block of normalized float PCM until write needs more
 * input. Full scale is 1.0, and decoded peaks can exceed it. Save the last
 * frame so the decoder can reuse its buffer. */
void audio_pcm_pipeline_begin_frame(audio_pcm_pipeline_t *pipeline,
                                    const float *samples, size_t frames,
                                    uint8_t channels);
/* Convert up to output_frames stereo frames. Returns early when the current
 * block needs more input. At EOF, end_of_stream lets interpolation hold the
 * last input frame. */
size_t audio_pcm_pipeline_write(audio_pcm_pipeline_t *pipeline,
                                audio_speed_t speed, uint8_t volume,
                                int16_t *output, size_t output_frames,
                                bool end_of_stream);

#endif
