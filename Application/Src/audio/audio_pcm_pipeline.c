#include "audio/audio_pcm_pipeline.h"

/* Decoded PCM becomes stereo, then goes through speed interpolation, volume,
 * and the filter bank before the Audio task hands it to I2S.
 * The speed sets how many quarter-frames to advance per output frame.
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
#ifdef AUDIO_BENCHMARK_AUTORUN
  case AUDIO_BENCH_SPEED_2_5X:
    return 10;
  case AUDIO_BENCH_SPEED_3_0X:
    return 12;
  case AUDIO_BENCH_SPEED_4_0X:
    return 16;
  case AUDIO_BENCH_SPEED_5_0X:
    return 20;
  case AUDIO_BENCH_SPEED_6_0X:
    return 24;
  case AUDIO_BENCH_SPEED_8_0X:
    return 32;
  case AUDIO_BENCH_SPEED_10_0X:
    return 40;
  case AUDIO_BENCH_SPEED_12_0X:
    return 48;
  case AUDIO_BENCH_SPEED_16_0X:
    return 64;
#endif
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

static float audio_pcm_interpolate(float first, float second, float fraction) {
  return first + (second - first) * fraction;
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
  /* Rebase the cursor to the new block while preserving its fraction. */
  pipeline->previous_last_frame = pipeline->last_frame;
  pipeline->position_quarters -=
      (int32_t)(pipeline->input_frames * AUDIO_PCM_QUARTERS_PER_FRAME);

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
  const uint8_t channels = pipeline->channels;
  const float gain = (float)volume / 100.0f;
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
      const float *samples = pipeline->input + index * channels;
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

    const float fraction =
        (float)fraction_quarters / AUDIO_PCM_QUARTERS_PER_FRAME;
    float samples[2] = {
        gain * audio_pcm_interpolate(first.left, second.left, fraction),
        gain * audio_pcm_interpolate(first.right, second.right, fraction),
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
