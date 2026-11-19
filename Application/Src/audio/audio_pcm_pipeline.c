#include "audio/audio_pcm_pipeline.h"

/* Decoded PCM becomes stereo, then goes through speed interpolation, volume,
 * and the filter bank before the Audio task hands it to I2S.
 * Source position advances by 2, 3, 4, 5, 6, or 8 quarters per output frame.
 * The I2S sample rate stays fixed for the track. */
static int32_t audio_pcm_pipeline_step_quarters(audio_speed_t speed) {
  switch (speed) {
  case AUDIO_SPEED_0_5X:
    return 2;
  case AUDIO_SPEED_0_75X:
    return 3;
  case AUDIO_SPEED_1_25X:
    return 5;
  case AUDIO_SPEED_1_5X:
    return 6;
  case AUDIO_SPEED_2_0X:
    return 8;
  default:
    return AUDIO_PCM_QUARTERS_PER_FRAME;
  }
}

static audio_pcm_stereo_frame_t audio_pcm_read_stereo(const int16_t *samples,
                                                      uint8_t channels) {
  return (audio_pcm_stereo_frame_t){
      .left = samples[0],
      .right = samples[channels == 2U ? 1U : 0U],
  };
}

/* Interpolate x = first + (second - first) * fraction_quarters / 4.
 * Then scale x by volume / 100. Both divisions truncate toward zero. */
static int16_t audio_pcm_interpolate_and_scale(int16_t first, int16_t second,
                                               int32_t fraction_quarters,
                                               uint8_t volume) {
  const int32_t difference = (int32_t)second - (int32_t)first;
  const int32_t sample =
      first + difference * fraction_quarters / AUDIO_PCM_QUARTERS_PER_FRAME;
  return (int16_t)(sample * (int32_t)volume / 100);
}

void audio_pcm_pipeline_reset(audio_pcm_pipeline_t *pipeline) {
  *pipeline = (audio_pcm_pipeline_t){0};
}

void audio_pcm_pipeline_configure(audio_pcm_pipeline_t *pipeline,
                                  uint32_t sample_rate, audio_filter_t filter,
                                  audio_eq_t equalizer) {
  audio_filter_bank_configure(&pipeline->filter_bank, sample_rate, filter,
                              equalizer);
}

void audio_pcm_pipeline_begin_frame(audio_pcm_pipeline_t *pipeline,
                                    const int16_t *samples, size_t frames,
                                    uint8_t channels) {
  if (pipeline->input != NULL) {
    /* Rebase the cursor to the new block while preserving its fraction. */
    pipeline->previous_last_frame = pipeline->last_frame;
    pipeline->position_quarters -=
        (int32_t)(pipeline->input_frames * AUDIO_PCM_QUARTERS_PER_FRAME);
  }

  pipeline->input = samples;
  pipeline->input_frames = frames;
  pipeline->channels = channels;
  pipeline->last_frame =
      audio_pcm_read_stereo(samples + (frames - 1U) * channels, channels);
}

size_t audio_pcm_pipeline_write(audio_pcm_pipeline_t *pipeline,
                                audio_speed_t speed, uint8_t volume,
                                int16_t *output, size_t output_frames,
                                bool end_of_stream) {
  if (pipeline->input == NULL) {
    return 0U;
  }

  const uint8_t channels = pipeline->channels;
  const int32_t step = audio_pcm_pipeline_step_quarters(speed);
  const int32_t end_quarters =
      (int32_t)(pipeline->input_frames * AUDIO_PCM_QUARTERS_PER_FRAME);
  size_t written = 0U;
  while (written < output_frames &&
         pipeline->position_quarters < end_quarters) {
    const int32_t position = pipeline->position_quarters;
    audio_pcm_stereo_frame_t first;
    audio_pcm_stereo_frame_t second;
    int32_t fraction_quarters;
    if (position < 0) {
      fraction_quarters = position + AUDIO_PCM_QUARTERS_PER_FRAME;
      first = pipeline->previous_last_frame;
      second = audio_pcm_read_stereo(pipeline->input, channels);
    } else {
      const size_t index = (size_t)(position / AUDIO_PCM_QUARTERS_PER_FRAME);
      fraction_quarters = position % AUDIO_PCM_QUARTERS_PER_FRAME;
      const int16_t *samples = pipeline->input + index * channels;
      first = audio_pcm_read_stereo(samples, channels);
      if (index + 1U < pipeline->input_frames) {
        second = audio_pcm_read_stereo(samples + channels, channels);
      } else if (fraction_quarters == 0 || end_of_stream) {
        second = pipeline->last_frame;
      } else {
        /* Interpolate this fraction once the next decoded block is ready. */
        break;
      }
    }

    output[2U * written] = audio_pcm_interpolate_and_scale(
        first.left, second.left, fraction_quarters, volume);
    output[2U * written + 1U] = audio_pcm_interpolate_and_scale(
        first.right, second.right, fraction_quarters, volume);
    ++written;
    pipeline->position_quarters += step;
  }

  if (written > 0U) {
    audio_filter_bank_process(&pipeline->filter_bank, output, written);
  }
  return written;
}
