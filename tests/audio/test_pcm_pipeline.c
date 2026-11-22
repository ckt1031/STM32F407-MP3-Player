#include "audio/audio_pcm_pipeline.h"
#include "unity.h"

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
  TEST_ASSERT_EQUAL_UINT(expected_frames, written);
  TEST_ASSERT_EQUAL_INT16_ARRAY(expected, output, written * 2U);
}

void setUp(void) {}
void tearDown(void) {}

static void test_mono_speed_interpolation_and_eof(void) {
  static const float mono[] = {0, PCM(4), PCM(8), PCM(12)};
  static const int16_t half_speed[] = {0, 0, 2, 2, 4, 4, 6, 6,
                                       8, 8, 10, 10, 12, 12, 12, 12};
  static const int16_t slowed[] = {0, 0, 3, 3, 6, 6,
                                   9, 9, 12, 12, 12, 12};
  static const int16_t sped[] = {0, 0, 5, 5, 10, 10, 12, 12};
  static const int16_t faster[] = {0, 0, 6, 6, 12, 12};
  static const int16_t fastest[] = {0, 0, 8, 8};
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
}

static void test_stereo_channel_order_and_volume(void) {
  static const float stereo[] = {PCM(1000), PCM(2000), PCM(3000), PCM(4000)};
  static const int16_t stereo_expected[] = {1000, 2000, 3000, 4000};
  static const int16_t reduced[] = {500, 1000, 1500, 2000};
  check_block(stereo, 2U, 2U, AUDIO_SPEED_1_0X, false, stereo_expected, 2U);

  audio_pcm_pipeline_t process;
  audio_pcm_pipeline_reset(&process);
  audio_pcm_pipeline_begin_frame(&process, stereo, 2U, 2U);
  int16_t output[4];
  size_t written =
      audio_pcm_pipeline_write(&process, AUDIO_SPEED_1_0X, 50U, output, 2U, false);
  TEST_ASSERT_EQUAL_UINT(2U, written);
  TEST_ASSERT_EQUAL_INT16_ARRAY(reduced, output, 4U);
}

static void test_overrange_samples_are_scaled_before_saturation(void) {
  audio_pcm_pipeline_t process;
  int16_t output[4];
  /* A decoded peak above full scale must survive until volume is applied. */
  static const float overrange[] = {1.25f, -1.25f};
  audio_pcm_pipeline_reset(&process);
  audio_pcm_pipeline_begin_frame(&process, overrange, 1U, 2U);
  size_t written =
      audio_pcm_pipeline_write(&process, AUDIO_SPEED_1_0X, 50U, output, 1U, false);
  TEST_ASSERT_EQUAL_UINT(1U, written);
  TEST_ASSERT_EQUAL_INT16(20480, output[0]);
  TEST_ASSERT_EQUAL_INT16(-20480, output[1]);
  static const int16_t saturated[] = {INT16_MAX, INT16_MIN};
  check_block(overrange, 1U, 2U, AUDIO_SPEED_1_0X, false, saturated, 1U);

  static const float boost[] = {0.25f, -0.25f, 0.75f, -0.75f};
  audio_pcm_pipeline_reset(&process);
  audio_pcm_pipeline_begin_frame(&process, boost, 2U, 2U);
  written =
      audio_pcm_pipeline_write(&process, AUDIO_SPEED_1_0X, 200U, output, 2U, false);
  TEST_ASSERT_EQUAL_UINT(2U, written);
  const int16_t boosted[] = {16384, -16384, INT16_MAX, INT16_MIN};
  TEST_ASSERT_EQUAL_INT16_ARRAY(boosted, output, 4U);
}

static void test_interpolation_across_decoder_frame_boundary(void) {
  audio_pcm_pipeline_t process;
  int16_t output[10];
  static const float mono[] = {0, PCM(4), PCM(8), PCM(12)};
  /* Linear interpolation crosses the decoder-frame boundary using the held
   * last sample. Global positions 0, 0.75, ..., 7.5 produce this sequence. */
  static const float second[] = {PCM(16), PCM(20), PCM(24), PCM(28)};
  static const int16_t joined[] = {0, 3, 6, 9, 12, 15, 18, 21, 24, 27, 30};
  audio_pcm_pipeline_reset(&process);
  audio_pcm_pipeline_begin_frame(&process, mono, 4U, 1U);
  size_t written =
      audio_pcm_pipeline_write(&process, AUDIO_SPEED_0_75X, 100U, output, 5U, false);
  TEST_ASSERT_EQUAL_UINT(5U, written);
  for (size_t i = 0U; i < 5U; ++i) {
    TEST_ASSERT_EQUAL_INT16(joined[i], output[i * 2U]);
    TEST_ASSERT_EQUAL_INT16(joined[i], output[i * 2U + 1U]);
  }
  audio_pcm_pipeline_begin_frame(&process, second, 4U, 1U);
  written =
      audio_pcm_pipeline_write(&process, AUDIO_SPEED_0_75X, 100U, output, 5U, false);
  TEST_ASSERT_EQUAL_UINT(5U, written);
  for (size_t i = 0U; i < 5U; ++i) {
    TEST_ASSERT_EQUAL_INT16(joined[i + 5U], output[i * 2U]);
    TEST_ASSERT_EQUAL_INT16(joined[i + 5U], output[i * 2U + 1U]);
  }
}

static void test_benchmark_rates_across_decoder_frame_boundary(void) {
  static const float first[] = {0, PCM(4), PCM(8)};
  static const float second[] = {PCM(12), PCM(16), PCM(20), PCM(24), PCM(28),
                                 PCM(32), PCM(36), PCM(40), PCM(44)};
  static const struct {
    audio_speed_t speed;
    size_t frames;
    int16_t expected[10];
  } cases[] = {
      {AUDIO_BENCH_SPEED_2_5X, 5U, {0, 0, 10, 10, 20, 20, 30, 30, 40, 40}},
      {AUDIO_BENCH_SPEED_3_0X, 4U, {0, 0, 12, 12, 24, 24, 36, 36}},
      {AUDIO_BENCH_SPEED_4_0X, 3U, {0, 0, 16, 16, 32, 32}},
      {AUDIO_BENCH_SPEED_5_0X, 3U, {0, 0, 20, 20, 40, 40}},
  };
  for (size_t i = 0U; i < sizeof(cases) / sizeof(cases[0]); ++i) {
    audio_pcm_pipeline_t process;
    int16_t output[12];
    audio_pcm_pipeline_reset(&process);
    audio_pcm_pipeline_begin_frame(&process, first, 3U, 1U);
    const size_t first_frames =
        audio_pcm_pipeline_write(&process, cases[i].speed, 100U, output, 6U, false);
    TEST_ASSERT_EQUAL_UINT(1U, first_frames);
    audio_pcm_pipeline_begin_frame(&process, second, 9U, 1U);
    const size_t second_frames = audio_pcm_pipeline_write(
        &process, cases[i].speed, 100U, output + 2U, 5U, true);
    TEST_ASSERT_EQUAL_UINT(cases[i].frames, first_frames + second_frames);
    TEST_ASSERT_EQUAL_INT16_ARRAY(cases[i].expected, output,
                                  cases[i].frames * 2U);
  }
}

static void test_low_pass_applies_to_both_output_channels(void) {
  audio_pcm_pipeline_t process;
  int16_t output[32];
  float dc[32];
  for (size_t i = 0U; i < 32U; ++i) {
    dc[i] = PCM(1000);
  }
  audio_pcm_pipeline_reset(&process);
  audio_pcm_pipeline_configure(&process, 48000U, AUDIO_FILTER_LOW_PASS,
                              (audio_eq_t){0});
  audio_pcm_pipeline_begin_frame(&process, dc, 32U, 1U);
  size_t written =
      audio_pcm_pipeline_write(&process, AUDIO_SPEED_1_0X, 100U, output, 16U, false);
  TEST_ASSERT_EQUAL_UINT(16U, written);
  TEST_ASSERT_TRUE(output[0] > 0 && output[0] < 500);
  TEST_ASSERT_TRUE(output[1] > 0 && output[1] < 500);
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_mono_speed_interpolation_and_eof);
  RUN_TEST(test_stereo_channel_order_and_volume);
  RUN_TEST(test_overrange_samples_are_scaled_before_saturation);
  RUN_TEST(test_interpolation_across_decoder_frame_boundary);
  RUN_TEST(test_benchmark_rates_across_decoder_frame_boundary);
  RUN_TEST(test_low_pass_applies_to_both_output_channels);
  return UNITY_END();
}
