#include "audio/audio_pcm_pipeline.h"

static int32_t audio_pcm_pipeline_step(audio_speed_t speed) {
  switch (speed) {
  case AUDIO_SPEED_0_75X:
    return 3;
  case AUDIO_SPEED_1_25X:
    return 5;
  default:
    return 4;
  }
}

static int16_t audio_pcm_pipeline_scale(int16_t first, int16_t second,
                                       int32_t fraction, uint8_t volume) {
  int32_t sample =
      first + ((int32_t)second - (int32_t)first) * fraction / 4;
  return (int16_t)(sample * (int32_t)volume / 100);
}

void audio_pcm_pipeline_reset(audio_pcm_pipeline_t *process) {
  process->frame = NULL;
  process->frame_frames = 0U;
  process->position_q4 = 0;
  process->channels = 0U;
  process->last[0] = 0;
  process->last[1] = 0;
  process->boundary[0] = 0;
  process->boundary[1] = 0;
  process->has_boundary = false;
  audio_filter_bank_reset(&process->dsp);
}

void audio_pcm_pipeline_configure(audio_pcm_pipeline_t *process,
                                 uint32_t sample_rate, audio_filter_t filter,
                                 audio_eq_t equalizer) {
  audio_filter_bank_configure(&process->dsp, sample_rate, filter, equalizer);
}

void audio_pcm_pipeline_begin_frame(audio_pcm_pipeline_t *process,
                                   const int16_t *samples, size_t frames,
                                   uint8_t channels) {
  if (process->frame != NULL) {
    process->boundary[0] = process->last[0];
    process->boundary[1] = process->last[1];
    process->has_boundary = true;
    process->position_q4 -= (int32_t)(process->frame_frames * 4U);
  }
  process->frame = samples;
  process->frame_frames = frames;
  process->channels = channels;
  size_t last = (frames - 1U) * channels;
  process->last[0] = samples[last];
  process->last[1] = samples[last + (channels == 2U ? 1U : 0U)];
}

size_t audio_pcm_pipeline_write(audio_pcm_pipeline_t *process,
                               audio_speed_t speed, uint8_t volume,
                               int16_t *output, size_t output_frames,
                               bool end_of_stream) {
  if (process->frame == NULL) {
    return 0U;
  }
  int32_t step = audio_pcm_pipeline_step(speed);
  int32_t frame_q4 = (int32_t)(process->frame_frames * 4U);
  size_t written = 0U;
  while (written < output_frames &&
         process->position_q4 < frame_q4) {
    int32_t position = process->position_q4;
    int32_t index;
    int32_t fraction;
    if (position < 0) {
      index = -1;
      fraction = position + 4;
    } else {
      index = position / 4;
      fraction = position % 4;
    }

    int16_t left_first;
    int16_t right_first;
    int16_t left_second;
    int16_t right_second;
    if (index < 0) {
      if (!process->has_boundary) {
        break;
      }
      left_first = process->boundary[0];
      right_first = process->boundary[1];
      left_second = process->frame[0];
      right_second =
          process->frame[process->channels == 2U ? 1U : 0U];
    } else {
      size_t sample = (size_t)index * process->channels;
      left_first = process->frame[sample];
      right_first = process->frame[
          sample + (process->channels == 2U ? 1U : 0U)];
      if ((size_t)(index + 1) < process->frame_frames) {
        sample += process->channels;
        left_second = process->frame[sample];
        right_second = process->frame[
            sample + (process->channels == 2U ? 1U : 0U)];
      } else if (fraction == 0 || end_of_stream) {
        left_second = process->last[0];
        right_second = process->last[1];
      } else {
        break;
      }
    }

    output[written * 2U] =
        audio_pcm_pipeline_scale(left_first, left_second, fraction, volume);
    output[written * 2U + 1U] =
        audio_pcm_pipeline_scale(right_first, right_second, fraction, volume);
    ++written;
    process->position_q4 += step;
  }
  if (written > 0U) {
    audio_filter_bank_process(&process->dsp, output, written);
  }
  return written;
}
