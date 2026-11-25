#include "audio/audio_pcm_pipeline.h"

#include "audio/audio_cubic_interpolation.h"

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

static audio_pcm_stereo_frame_t audio_pcm_read_stereo(const float *samples,
                                                      uint8_t channels) {
  return (audio_pcm_stereo_frame_t){
      .left = samples[0],
      .right = samples[channels == 2U ? 1U : 0U],
  };
}

/* index is relative to the current block. The pipeline supplies indices from
 * -3 through input_frames, clamping the stream edges to the nearest frame. */
static audio_pcm_stereo_frame_t audio_pcm_frame_at(
    const audio_pcm_pipeline_t *pipeline, int32_t index) {
  if (index < 0) {
    if (pipeline->has_previous_tail) {
      return pipeline->previous_tail[index + 3];
    }
    return audio_pcm_read_stereo(pipeline->input, pipeline->channels);
  }
  if ((size_t)index < pipeline->input_frames) {
    return audio_pcm_read_stereo(
        pipeline->input + (size_t)index * pipeline->channels,
        pipeline->channels);
  }
  return pipeline->current_tail[2];
}

static int16_t audio_pcm_quantize(float sample) {
  const float scaled = sample * 32768.0f;
  const float rounded = scaled >= 0.0f ? scaled + 0.5f : scaled - 0.5f;
  if (rounded >= (float)INT16_MAX) {
    return INT16_MAX;
  }
  if (rounded <= (float)INT16_MIN) {
    return INT16_MIN;
  }
  return (int16_t)rounded;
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
                                    const float *samples, size_t frames,
                                    uint8_t channels) {
  if (pipeline->input != NULL) {
    pipeline->previous_tail[0] = pipeline->current_tail[0];
    pipeline->previous_tail[1] = pipeline->current_tail[1];
    pipeline->previous_tail[2] = pipeline->current_tail[2];
    pipeline->has_previous_tail = true;
  }
  /* Rebase the cursor to the new block while preserving its fraction. */
  pipeline->position_quarters -=
      (int32_t)(pipeline->input_frames * AUDIO_PCM_QUARTERS_PER_FRAME);

  pipeline->input = samples;
  pipeline->input_frames = frames;
  pipeline->channels = channels;
  const size_t third_last = frames >= 3U ? frames - 3U : 0U;
  const size_t second_last = frames >= 2U ? frames - 2U : 0U;
  pipeline->current_tail[0] =
      audio_pcm_read_stereo(samples + third_last * channels, channels);
  pipeline->current_tail[1] =
      audio_pcm_read_stereo(samples + second_last * channels, channels);
  pipeline->current_tail[2] = audio_pcm_read_stereo(
      samples + (frames - 1U) * channels, channels);
}

size_t audio_pcm_pipeline_write(audio_pcm_pipeline_t *pipeline,
                                audio_speed_t speed, uint8_t volume,
                                int16_t *output, size_t output_frames,
                                bool end_of_stream) {
  const float gain = (float)volume / 100.0f;
  const int32_t step = audio_pcm_pipeline_step_quarters(speed);
  const int32_t end_quarters =
      (int32_t)(pipeline->input_frames * AUDIO_PCM_QUARTERS_PER_FRAME);
  size_t written = 0U;
  while (written < output_frames &&
         pipeline->position_quarters < end_quarters) {
    const int32_t position = pipeline->position_quarters;
    const int32_t index =
        position >= 0
            ? position / AUDIO_PCM_QUARTERS_PER_FRAME
            : (position - (AUDIO_PCM_QUARTERS_PER_FRAME - 1)) /
                  AUDIO_PCM_QUARTERS_PER_FRAME;
    const int32_t fraction_quarters =
        position - index * AUDIO_PCM_QUARTERS_PER_FRAME;
    if (fraction_quarters != 0 && !end_of_stream &&
        index + 2 >= (int32_t)pipeline->input_frames) {
      /* The segment needs x[i+2] from the next decoded block. */
      break;
    }

    audio_pcm_stereo_frame_t before = audio_pcm_frame_at(pipeline, index - 1);
    audio_pcm_stereo_frame_t first = audio_pcm_frame_at(pipeline, index);
    audio_pcm_stereo_frame_t second =
        audio_pcm_frame_at(pipeline, index + 1);
    audio_pcm_stereo_frame_t after = audio_pcm_frame_at(pipeline, index + 2);
    if (end_of_stream && fraction_quarters != 0 &&
        index + 1 >= (int32_t)pipeline->input_frames) {
      before = first;
      second = first;
      after = first;
    }

    const float fraction =
        (float)fraction_quarters / AUDIO_PCM_QUARTERS_PER_FRAME;
    float samples[2] = {
        gain * audio_cubic_interpolate(before.left, first.left, second.left,
                                       after.left, fraction),
        gain * audio_cubic_interpolate(before.right, first.right, second.right,
                                       after.right, fraction),
    };
    audio_filter_bank_process(&pipeline->filter_bank, samples);
    /* Quantize after volume and the full EQ cascade, at the I2S boundary. */
    output[2U * written] = audio_pcm_quantize(samples[0]);
    output[2U * written + 1U] = audio_pcm_quantize(samples[1]);
    ++written;
    pipeline->position_quarters += step;
  }

  return written;
}
