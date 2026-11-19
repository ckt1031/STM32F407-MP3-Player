#include "audio/audio_filter.h"
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define TEST_RATE 48000U

static float dsp_rms(audio_filter_t filter, audio_eq_t equalizer,
                     float frequency) {
  audio_filter_bank_t dsp;
  audio_filter_bank_reset(&dsp);
  audio_filter_bank_configure(&dsp, TEST_RATE, filter, equalizer);
  int16_t samples[254];
  float squared = 0.0f;
  size_t measured = 0U;
  size_t frame = 0U;
  while (frame < TEST_RATE) {
    for (size_t i = 0U; i < 127U; ++i) {
      int16_t value = (int16_t)lrintf(
          4000.0f * sinf(2.0f * 3.14159265358979323846f * frequency *
                         (float)(frame + i) / (float)TEST_RATE));
      samples[2U * i] = value;
      samples[2U * i + 1U] = value;
    }
    audio_filter_bank_process(&dsp, samples, 127U);
    if (frame >= TEST_RATE / 2U) {
      for (size_t i = 0U; i < 127U; ++i) {
        float value = samples[2U * i];
        squared += value * value;
        ++measured;
      }
    }
    frame += 127U;
  }
  return sqrtf(squared / (float)measured);
}

static void check_filter(audio_filter_t filter, float passed_hz,
                         float blocked_hz) {
  const audio_eq_t flat = {0};
  float passed = dsp_rms(filter, flat, passed_hz);
  float blocked = dsp_rms(filter, flat, blocked_hz);
  assert(passed > 2200.0f);
  assert(blocked < 900.0f);
}

static void check_history_lifecycle(void) {
  audio_filter_bank_t dsp;
  audio_filter_bank_reset(&dsp);
  audio_filter_bank_configure(&dsp, TEST_RATE, AUDIO_FILTER_LOW_PASS,
                              (audio_eq_t){0});

  int16_t samples[254];
  for (size_t i = 0U; i < sizeof(samples) / sizeof(samples[0]); ++i) {
    samples[i] = 1000;
  }
  audio_filter_bank_process(&dsp, samples, 127U);

  const audio_biquad_history_t retained =
      dsp.stages[AUDIO_FILTER_STAGE_TONE].history[0];
  assert(retained.z1 != 0.0f || retained.z2 != 0.0f);
  audio_filter_bank_configure(&dsp, TEST_RATE, AUDIO_FILTER_LOW_PASS,
                              (audio_eq_t){.bass = 12});
  assert(dsp.stages[AUDIO_FILTER_STAGE_TONE].enabled);
  assert(dsp.stages[AUDIO_FILTER_STAGE_TONE].history[0].z1 == retained.z1);
  assert(dsp.stages[AUDIO_FILTER_STAGE_TONE].history[0].z2 == retained.z2);

  audio_filter_bank_configure(&dsp, TEST_RATE, AUDIO_FILTER_BYPASS,
                              (audio_eq_t){0});
  for (size_t i = 0U; i < AUDIO_FILTER_STAGE_COUNT; ++i) {
    assert(!dsp.stages[i].enabled);
    assert(dsp.stages[i].history[0].z1 == 0.0f);
    assert(dsp.stages[i].history[0].z2 == 0.0f);
    assert(dsp.stages[i].history[1].z1 == 0.0f);
    assert(dsp.stages[i].history[1].z2 == 0.0f);
  }
}

int main(void) {
  audio_filter_bank_t dsp;
  audio_filter_bank_reset(&dsp);
  int16_t bypass[] = {-32768, 32767, -1000, 1000, 17, -23};
  static const int16_t expected[] = {-32768, 32767, -1000, 1000, 17, -23};
  audio_filter_bank_process(&dsp, bypass, 3U);
  for (size_t i = 0U; i < sizeof(bypass) / sizeof(bypass[0]); ++i) {
    assert(bypass[i] == expected[i]);
  }

  check_filter(AUDIO_FILTER_LOW_PASS, 500.0f, 10000.0f);
  check_filter(AUDIO_FILTER_HIGH_PASS, 5000.0f, 60.0f);
  check_history_lifecycle();

  const audio_eq_t flat = {0};
  const audio_eq_t bass = {.bass = 12};
  const audio_eq_t bass_cut = {.bass = -12};
  const audio_eq_t mid = {.mid = 12};
  const audio_eq_t treble = {.treble = 12};
  float baseline_low = dsp_rms(AUDIO_FILTER_BYPASS, flat, 100.0f);
  float baseline_mid = dsp_rms(AUDIO_FILTER_BYPASS, flat, 1000.0f);
  float baseline_high = dsp_rms(AUDIO_FILTER_BYPASS, flat, 8000.0f);
  assert(dsp_rms(AUDIO_FILTER_BYPASS, bass, 100.0f) > 2.0f * baseline_low);
  assert(dsp_rms(AUDIO_FILTER_BYPASS, bass_cut, 100.0f) <
         0.6f * baseline_low);
  assert(dsp_rms(AUDIO_FILTER_BYPASS, mid, 1000.0f) > 2.0f * baseline_mid);
  assert(dsp_rms(AUDIO_FILTER_BYPASS, treble, 8000.0f) >
         2.0f * baseline_high);
  assert(dsp_rms(AUDIO_FILTER_BYPASS, bass, 1000.0f) >
         0.85f * baseline_mid);
  assert(dsp_rms(AUDIO_FILTER_BYPASS, treble, 1000.0f) >
         0.85f * baseline_mid);

  int16_t continuous[254];
  int16_t split[254];
  for (size_t i = 0U; i < 254U; ++i) {
    continuous[i] = (int16_t)((int32_t)(i * 7919U) % 20001 - 10000);
  }
  memcpy(split, continuous, sizeof(split));
  audio_filter_bank_t whole_dsp;
  audio_filter_bank_reset(&whole_dsp);
  audio_filter_bank_configure(&whole_dsp, TEST_RATE, AUDIO_FILTER_LOW_PASS, bass);
  audio_filter_bank_t split_dsp;
  audio_filter_bank_reset(&split_dsp);
  audio_filter_bank_configure(&split_dsp, TEST_RATE, AUDIO_FILTER_LOW_PASS, bass);
  audio_filter_bank_process(&whole_dsp, continuous, 127U);
  audio_filter_bank_process(&split_dsp, split, 50U);
  audio_filter_bank_process(&split_dsp, split + 100U, 77U);
  assert(memcmp(continuous, split, sizeof(continuous)) == 0);

  const audio_eq_t full_boost = {.bass = 12, .mid = 12, .treble = 12};
  int16_t full_scale[2048];
  audio_filter_bank_reset(&dsp);
  audio_filter_bank_configure(&dsp, TEST_RATE, AUDIO_FILTER_BYPASS, full_boost);
  for (size_t i = 0U; i < 2048U; ++i) {
    full_scale[i] = INT16_MAX;
  }
  /* Exercise the positive and negative float-to-int16 saturation paths under
   * UBSan after the low shelf reaches steady state. */
  audio_filter_bank_process(&dsp, full_scale, 1024U);
  assert(full_scale[2047] == INT16_MAX);
  audio_filter_bank_reset(&dsp);
  audio_filter_bank_configure(&dsp, TEST_RATE, AUDIO_FILTER_BYPASS,
                      (audio_eq_t){.bass = 12, .mid = 12, .treble = 12});
  for (size_t i = 0U; i < 2048U; ++i) {
    full_scale[i] = INT16_MIN;
  }
  audio_filter_bank_process(&dsp, full_scale, 1024U);
  assert(full_scale[2047] == INT16_MIN);
  puts("Audio DSP: bypass, filters, EQ, history and clipping checks passed");
}
