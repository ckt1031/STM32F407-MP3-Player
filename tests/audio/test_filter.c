#include "audio/audio_filter.h"
#include "unity.h"
#include <math.h>
#include <stdint.h>

#define TEST_RATE 48000U

static float dsp_rms(audio_filter_t filter, audio_eq_t equalizer,
                     float frequency) {
  audio_filter_bank_t dsp;
  audio_filter_bank_reset(&dsp);
  audio_filter_bank_configure(&dsp, TEST_RATE, filter, equalizer);
  float squared = 0.0f;
  size_t measured = 0U;
  for (size_t frame = 0U; frame < TEST_RATE; ++frame) {
    const float value =
        0.125f * sinf(2.0f * 3.14159265358979323846f * frequency *
                      (float)frame / (float)TEST_RATE);
    float samples[2] = {value, value};
    audio_filter_bank_process(&dsp, samples);
    if (frame >= TEST_RATE / 2U) {
      squared += samples[0] * samples[0];
      ++measured;
    }
  }
  return sqrtf(squared / (float)measured);
}

static void check_filter(audio_filter_t filter, float passed_hz,
                         float blocked_hz) {
  const audio_eq_t flat = {0};
  float passed = dsp_rms(filter, flat, passed_hz);
  float blocked = dsp_rms(filter, flat, blocked_hz);
  TEST_ASSERT_TRUE(passed > 0.069f);
  TEST_ASSERT_TRUE(blocked < 0.028f);
}

static void test_coefficient_changes_preserve_and_clear_history(void) {
  audio_filter_bank_t dsp;
  audio_filter_bank_reset(&dsp);
  audio_filter_bank_configure(&dsp, TEST_RATE, AUDIO_FILTER_LOW_PASS,
                              (audio_eq_t){0});

  for (size_t i = 0U; i < 127U; ++i) {
    float samples[2] = {0.25f, 0.25f};
    audio_filter_bank_process(&dsp, samples);
  }

  const audio_biquad_history_t retained =
      dsp.stages[AUDIO_FILTER_STAGE_TONE].history[0];
  TEST_ASSERT_TRUE(retained.z1 != 0.0f || retained.z2 != 0.0f);
  audio_filter_bank_configure(&dsp, TEST_RATE, AUDIO_FILTER_LOW_PASS,
                              (audio_eq_t){.bass = 12});
  TEST_ASSERT_TRUE(dsp.stages[AUDIO_FILTER_STAGE_TONE].enabled);
  TEST_ASSERT_TRUE(dsp.stages[AUDIO_FILTER_STAGE_TONE].history[0].z1 == retained.z1);
  TEST_ASSERT_TRUE(dsp.stages[AUDIO_FILTER_STAGE_TONE].history[0].z2 == retained.z2);

  audio_filter_bank_configure(&dsp, TEST_RATE, AUDIO_FILTER_BYPASS,
                              (audio_eq_t){0});
  for (size_t i = 0U; i < AUDIO_FILTER_STAGE_COUNT; ++i) {
    TEST_ASSERT_FALSE(dsp.stages[i].enabled);
    TEST_ASSERT_TRUE(dsp.stages[i].history[0].z1 == 0.0f);
    TEST_ASSERT_TRUE(dsp.stages[i].history[0].z2 == 0.0f);
    TEST_ASSERT_TRUE(dsp.stages[i].history[1].z1 == 0.0f);
    TEST_ASSERT_TRUE(dsp.stages[i].history[1].z2 == 0.0f);
  }
}

void setUp(void) {}
void tearDown(void) {}

static void test_bypass_preserves_overrange_samples(void) {
  audio_filter_bank_t dsp;
  audio_filter_bank_reset(&dsp);
  float bypass[2] = {-1.25f, 1.25f};
  audio_filter_bank_process(&dsp, bypass);
  TEST_ASSERT_TRUE(bypass[0] == -1.25f && bypass[1] == 1.25f);
}

static void test_low_and_high_pass_response(void) {
  check_filter(AUDIO_FILTER_LOW_PASS, 500.0f, 10000.0f);
  check_filter(AUDIO_FILTER_HIGH_PASS, 5000.0f, 60.0f);
}

static void test_eq_response_by_band(void) {
  const audio_eq_t flat = {0};
  const audio_eq_t bass = {.bass = 12};
  const audio_eq_t bass_cut = {.bass = -12};
  const audio_eq_t mid = {.mid = 12};
  const audio_eq_t treble = {.treble = 12};
  float baseline_low = dsp_rms(AUDIO_FILTER_BYPASS, flat, 100.0f);
  float baseline_mid = dsp_rms(AUDIO_FILTER_BYPASS, flat, 1000.0f);
  float baseline_high = dsp_rms(AUDIO_FILTER_BYPASS, flat, 8000.0f);
  /* RBJ S = 1 reference gains near the shelf transitions at 48 kHz. */
  TEST_ASSERT_FLOAT_WITHIN(0.005f, 3.05165f,
                          dsp_rms(AUDIO_FILTER_BYPASS, bass, 100.0f) /
                              baseline_low);
  TEST_ASSERT_FLOAT_WITHIN(0.005f, 0.32769f,
                          dsp_rms(AUDIO_FILTER_BYPASS, bass_cut, 100.0f) /
                              baseline_low);
  TEST_ASSERT_TRUE(dsp_rms(AUDIO_FILTER_BYPASS, mid, 1000.0f) > 2.0f * baseline_mid);
  TEST_ASSERT_FLOAT_WITHIN(0.005f, 3.32596f,
                          dsp_rms(AUDIO_FILTER_BYPASS, treble, 8000.0f) /
                              baseline_high);
  TEST_ASSERT_TRUE(dsp_rms(AUDIO_FILTER_BYPASS, bass, 1000.0f) >
         0.85f * baseline_mid);
  TEST_ASSERT_TRUE(dsp_rms(AUDIO_FILTER_BYPASS, treble, 1000.0f) >
         0.85f * baseline_mid);
}

static void test_eq_preserves_headroom_before_final_saturation(void) {
  audio_filter_bank_t dsp;
  const audio_eq_t full_boost = {.bass = 12, .mid = 12, .treble = 12};
  audio_filter_bank_reset(&dsp);
  audio_filter_bank_configure(&dsp, TEST_RATE, AUDIO_FILTER_BYPASS, full_boost);
  float boosted[2];
  for (size_t i = 0U; i < 1024U; ++i) {
    boosted[0] = 0.5f;
    boosted[1] = -0.5f;
    audio_filter_bank_process(&dsp, boosted);
  }
  TEST_ASSERT_TRUE(boosted[0] > 1.9f && boosted[1] < -1.9f);
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_bypass_preserves_overrange_samples);
  RUN_TEST(test_low_and_high_pass_response);
  RUN_TEST(test_coefficient_changes_preserve_and_clear_history);
  RUN_TEST(test_eq_response_by_band);
  RUN_TEST(test_eq_preserves_headroom_before_final_saturation);
  return UNITY_END();
}
