#include "audio/audio_pcm_pipeline.h"
#include <assert.h>
#include <stdio.h>

#define PCM(value) ((value) / 32768.0f)

static void check_block(const float *input, size_t frames, uint8_t channels,
                        audio_speed_t speed, bool end,
                        const int16_t *expected, size_t expected_frames) {
  audio_pcm_pipeline_t process;
  audio_pcm_pipeline_reset(&process);
  audio_pcm_pipeline_begin_frame(&process, input, frames, channels);
  int16_t output[32] = {0};
  size_t written = audio_pcm_pipeline_write(&process, speed, 100U, output,
                                           expected_frames, end);
  assert(written == expected_frames);
  for (size_t i = 0U; i < written * 2U; ++i) {
    assert(output[i] == expected[i]);
  }
}

int main(void) {
  static const float mono[] = {0, PCM(4), PCM(8), PCM(12)};
  static const int16_t half_speed[] = {0, 0, 2, 2, 4, 4, 6, 6,
                                       8, 8, 10, 10, 12, 12, 12, 12};
  static const int16_t slowed[] = {0, 0, 3, 3, 6, 6,
                                   9, 9, 12, 12, 12, 12};
  static const int16_t sped[] = {0, 0, 5, 5, 10, 10, 12, 12};
  static const int16_t faster[] = {0, 0, 6, 6, 12, 12};
  static const int16_t fastest[] = {0, 0, 8, 8};
  static const float stereo[] = {PCM(1000), PCM(2000), PCM(3000), PCM(4000)};
  static const int16_t stereo_expected[] = {1000, 2000, 3000, 4000};

  check_block(mono, 4U, 1U, AUDIO_SPEED_0_5X, true, half_speed,
              sizeof(half_speed) / sizeof(half_speed[0]) / 2U);
  check_block(mono, 4U, 1U, AUDIO_SPEED_0_75X, true, slowed,
              sizeof(slowed) / sizeof(slowed[0]) / 2U);
  check_block(mono, 4U, 1U, AUDIO_SPEED_1_25X, true, sped,
              sizeof(sped) / sizeof(sped[0]) / 2U);
  check_block(mono, 4U, 1U, AUDIO_SPEED_1_5X, true, faster,
              sizeof(faster) / sizeof(faster[0]) / 2U);
  check_block(mono, 4U, 1U, AUDIO_SPEED_2_0X, true, fastest,
              sizeof(fastest) / sizeof(fastest[0]) / 2U);
  check_block(stereo, 2U, 2U, AUDIO_SPEED_1_0X, false, stereo_expected, 2U);

  audio_pcm_pipeline_t process;
  audio_pcm_pipeline_reset(&process);
  audio_pcm_pipeline_begin_frame(&process, stereo, 2U, 2U);
  int16_t output[32] = {0};
  assert(audio_pcm_pipeline_write(&process, AUDIO_SPEED_1_0X, 50U, output, 2U,
                                 false) == 2U);
  assert(output[0] == 500 && output[1] == 1000 && output[2] == 1500 &&
         output[3] == 2000);

  /* A decoded peak above full scale must survive until volume is applied. */
  static const float overrange[] = {1.25f, -1.25f};
  audio_pcm_pipeline_reset(&process);
  audio_pcm_pipeline_begin_frame(&process, overrange, 1U, 2U);
  assert(audio_pcm_pipeline_write(&process, AUDIO_SPEED_1_0X, 50U, output,
                                 1U, false) == 1U);
  assert(output[0] == 20480 && output[1] == -20480);
  static const int16_t saturated[] = {INT16_MAX, INT16_MIN};
  check_block(overrange, 1U, 2U, AUDIO_SPEED_1_0X, false, saturated, 1U);

  static const float boost[] = {0.25f, -0.25f, 0.75f, -0.75f};
  audio_pcm_pipeline_reset(&process);
  audio_pcm_pipeline_begin_frame(&process, boost, 2U, 2U);
  assert(audio_pcm_pipeline_write(&process, AUDIO_SPEED_1_0X, 200U, output,
                                 2U, false) == 2U);
  assert(output[0] == 16384 && output[1] == -16384 &&
         output[2] == INT16_MAX && output[3] == INT16_MIN);

  /* Linear interpolation crosses the decoder-frame boundary using the held
   * last sample. Global positions 0, 0.75, ..., 7.5 produce this sequence. */
  static const float second[] = {PCM(16), PCM(20), PCM(24), PCM(28)};
  static const int16_t joined[] = {0, 3, 6, 9, 12, 15, 18, 21, 24, 27, 30};
  audio_pcm_pipeline_reset(&process);
  audio_pcm_pipeline_begin_frame(&process, mono, 4U, 1U);
  assert(audio_pcm_pipeline_write(&process, AUDIO_SPEED_0_75X, 100U, output, 5U,
                                 false) == 5U);
  for (size_t i = 0U; i < 5U; ++i) {
    assert(output[i * 2U] == joined[i]);
  }
  audio_pcm_pipeline_begin_frame(&process, second, 4U, 1U);
  assert(audio_pcm_pipeline_write(&process, AUDIO_SPEED_0_75X, 100U, output, 5U,
                                 false) == 5U);
  for (size_t i = 0U; i < 5U; ++i) {
    assert(output[i * 2U] == joined[i + 5U]);
  }

  float dc[32];
  for (size_t i = 0U; i < 32U; ++i) {
    dc[i] = PCM(1000);
  }
  audio_pcm_pipeline_reset(&process);
  audio_pcm_pipeline_configure(&process, 48000U, AUDIO_FILTER_LOW_PASS,
                              (audio_eq_t){0});
  audio_pcm_pipeline_begin_frame(&process, dc, 32U, 1U);
  assert(audio_pcm_pipeline_write(&process, AUDIO_SPEED_1_0X, 100U, output,
                                 16U, false) == 16U);
  assert(output[0] > 0 && output[0] < 500);
  assert(output[1] > 0 && output[1] < 500);

  puts("Audio post-process: interpolation, rates, stereo and boundaries "
       "passed");
}
