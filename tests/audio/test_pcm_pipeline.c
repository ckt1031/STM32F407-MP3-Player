#include "audio/audio_pcm_pipeline.h"
#include "audio/audio_cubic_interpolation.h"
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

static void test_cubic_hermite_interpolation(void) {
  static const float mono[] = {0, PCM(16000), 0, 0};
  static const int16_t expected[] = {
      0, 0, 9000, 9000, 16000, 16000, 9000, 9000,
      0, 0, -1000, -1000, 0, 0, 0, 0,
  };
  TEST_ASSERT_TRUE(audio_cubic_interpolate(0, 0, 16000, 0, 0) == 0.0f);
  TEST_ASSERT_TRUE(audio_cubic_interpolate(0, 0, 16000, 0, 1) == 16000.0f);
  TEST_ASSERT_TRUE(audio_cubic_interpolate(0, 4, 8, 12, 0.5f) == 6.0f);
  check_block(mono, 4U, 1U, AUDIO_SPEED_0_5X, true, expected,
              sizeof(expected) / sizeof(expected[0]) / 2U);
}

static void test_interpolation_across_decoder_frame_boundary(void) {
  audio_pcm_pipeline_t process;
  int16_t output[10];
  static const float mono[] = {0, PCM(4), PCM(8), PCM(12)};
  static const float second[] = {PCM(16), PCM(20), PCM(24), PCM(28)};
  static const int16_t first_expected[] = {0, 3, 6};
  static const int16_t second_expected[] = {9, 12, 15, 18, 21};
  static const int16_t third_expected[] = {24};
  static const int16_t eof_expected[] = {27, 28};
  audio_pcm_pipeline_reset(&process);
  audio_pcm_pipeline_begin_frame(&process, mono, 4U, 1U);
  size_t written =
      audio_pcm_pipeline_write(&process, AUDIO_SPEED_0_75X, 100U, output, 5U, false);
  /* Position 2.25 needs x[4] from the next block as the cubic Hermite tail. */
  TEST_ASSERT_EQUAL_UINT(3U, written);
  for (size_t i = 0U; i < written; ++i) {
    TEST_ASSERT_EQUAL_INT16(first_expected[i], output[i * 2U]);
    TEST_ASSERT_EQUAL_INT16(first_expected[i], output[i * 2U + 1U]);
  }
  audio_pcm_pipeline_begin_frame(&process, second, 4U, 1U);
  written =
      audio_pcm_pipeline_write(&process, AUDIO_SPEED_0_75X, 100U, output, 5U, false);
  TEST_ASSERT_EQUAL_UINT(5U, written);
  for (size_t i = 0U; i < 5U; ++i) {
    TEST_ASSERT_EQUAL_INT16(second_expected[i], output[i * 2U]);
    TEST_ASSERT_EQUAL_INT16(second_expected[i], output[i * 2U + 1U]);
  }
  written =
      audio_pcm_pipeline_write(&process, AUDIO_SPEED_0_75X, 100U, output, 5U, false);
  TEST_ASSERT_EQUAL_UINT(1U, written);
  for (size_t i = 0U; i < written; ++i) {
    TEST_ASSERT_EQUAL_INT16(third_expected[i], output[i * 2U]);
    TEST_ASSERT_EQUAL_INT16(third_expected[i], output[i * 2U + 1U]);
  }
  written =
      audio_pcm_pipeline_write(&process, AUDIO_SPEED_0_75X, 100U, output, 5U, true);
  TEST_ASSERT_EQUAL_UINT(2U, written);
  for (size_t i = 0U; i < written; ++i) {
    TEST_ASSERT_EQUAL_INT16(eof_expected[i], output[i * 2U]);
    TEST_ASSERT_EQUAL_INT16(eof_expected[i], output[i * 2U + 1U]);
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
  RUN_TEST(test_cubic_hermite_interpolation);
  RUN_TEST(test_interpolation_across_decoder_frame_boundary);
  RUN_TEST(test_low_pass_applies_to_both_output_channels);
  return UNITY_END();
}
