#include "audio/audio_spectrum.h"

#include "cmsis_os2.h"
#include "stm32f4xx_hal.h"
#include "arm_math.h"
#include <math.h>
#include <string.h>

#ifndef AUDIO_CPU_RAM
#define AUDIO_CPU_RAM __attribute__((section(".ccmram"), aligned(8)))
#endif

#define SPECTRUM_FFT_SIZE 1024U
#define SPECTRUM_MIN_HZ 40.0f
#define SPECTRUM_MAX_HZ 16000.0f
#define SPECTRUM_MIN_DB (-60.0f)
#define SPECTRUM_MIN_AMPLITUDE 0.001f
#define SPECTRUM_PI 3.14159265358979323846f
#define SPECTRUM_QUEUE_DEPTH 2U

static AUDIO_CPU_RAM arm_rfft_fast_instance_f32 fft;
static AUDIO_CPU_RAM float window[SPECTRUM_FFT_SIZE];
static AUDIO_CPU_RAM float fft_input[SPECTRUM_FFT_SIZE];
static AUDIO_CPU_RAM float fft_output[SPECTRUM_FFT_SIZE];
static AUDIO_CPU_RAM uint16_t bin_start[AUDIO_SPECTRUM_BAR_COUNT];
static AUDIO_CPU_RAM uint16_t bin_end[AUDIO_SPECTRUM_BAR_COUNT];
static AUDIO_CPU_RAM uint8_t smoothed[AUDIO_SPECTRUM_BAR_COUNT];
static uint32_t mapped_sample_rate;
static osMessageQueueId_t frames;

static uint16_t frequency_to_bin(float frequency, uint32_t sample_rate) {
  float bin = frequency * (float)SPECTRUM_FFT_SIZE / (float)sample_rate;
  uint16_t rounded = (uint16_t)(bin + 0.5f);
  if (rounded < 1U) {
    return 1U;
  }
  if (rounded > SPECTRUM_FFT_SIZE / 2U) {
    return SPECTRUM_FFT_SIZE / 2U;
  }
  return rounded;
}

static void map_bars(uint32_t sample_rate) {
  const float ratio = SPECTRUM_MAX_HZ / SPECTRUM_MIN_HZ;
  uint16_t previous = 1U;
  for (size_t bar = 0U; bar < AUDIO_SPECTRUM_BAR_COUNT; ++bar) {
    const float fraction =
        (float)(bar + 1U) / (float)AUDIO_SPECTRUM_BAR_COUNT;
    uint16_t next = frequency_to_bin(
        SPECTRUM_MIN_HZ * powf(ratio, fraction), sample_rate);
    if (next <= previous) {
      next = previous + 1U;
    }
    bin_start[bar] = previous;
    bin_end[bar] = next;
    previous = next;
  }
  mapped_sample_rate = sample_rate;
}

static uint8_t amplitude_to_height(float amplitude) {
  if (amplitude <= SPECTRUM_MIN_AMPLITUDE) {
    return 0U;
  }
  const float decibels = 20.0f * log10f(amplitude);
  if (decibels >= 0.0f) {
    return AUDIO_SPECTRUM_MAX_HEIGHT;
  }
  return (uint8_t)((decibels - SPECTRUM_MIN_DB) *
                       (float)AUDIO_SPECTRUM_MAX_HEIGHT /
                       (-SPECTRUM_MIN_DB) +
                   0.5f);
}

bool audio_spectrum_init(void) {
  frames =
      osMessageQueueNew(SPECTRUM_QUEUE_DEPTH, sizeof(audio_spectrum_frame_t),
                        NULL);
  if (frames == NULL) {
    return false;
  }

  const float denominator = (float)SPECTRUM_FFT_SIZE;
  for (uint16_t i = 0U; i < SPECTRUM_FFT_SIZE; ++i) {
    window[i] = 0.5f -
                0.5f * cosf(2.0f * SPECTRUM_PI * (float)i / denominator);
  }
  memset(smoothed, 0, sizeof(smoothed));

  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
  DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

  return arm_rfft_fast_init_f32(&fft, SPECTRUM_FFT_SIZE) == ARM_MATH_SUCCESS;
}

void audio_spectrum_update(const int16_t *pcm, size_t frames_available,
                           uint32_t sample_rate) {
  if (sample_rate == 0U || frames_available < SPECTRUM_FFT_SIZE) {
    return;
  }
  if (mapped_sample_rate != sample_rate) {
    map_bars(sample_rate);
  }

  const int16_t *source =
      pcm + (frames_available - SPECTRUM_FFT_SIZE) * 2U;
  for (uint16_t i = 0U; i < SPECTRUM_FFT_SIZE; ++i) {
    const float mono =
        ((float)source[2U * i] + (float)source[2U * i + 1U]) *
        (0.5f / 32768.0f);
    fft_input[i] = mono * window[i];
  }

  const uint32_t start_cycles = DWT->CYCCNT;
  arm_rfft_fast_f32(&fft, fft_input, fft_output, 0U);

  audio_spectrum_frame_t frame = {
      .sample_rate = sample_rate,
  };
  for (size_t bar = 0U; bar < AUDIO_SPECTRUM_BAR_COUNT; ++bar) {
    float peak_power = 0.0f;
    for (uint16_t bin = bin_start[bar]; bin < bin_end[bar]; ++bin) {
      float real;
      float imaginary = 0.0f;
      if (bin == SPECTRUM_FFT_SIZE / 2U) {
        real = fft_output[1];
      } else {
        real = fft_output[2U * bin];
        imaginary = fft_output[2U * bin + 1U];
      }
      const float power = real * real + imaginary * imaginary;
      if (power > peak_power) {
        peak_power = power;
      }
    }

    const float amplitude =
        sqrtf(peak_power) * (4.0f / (float)SPECTRUM_FFT_SIZE);
    const uint8_t target = amplitude_to_height(amplitude);
    if (target >= smoothed[bar]) {
      smoothed[bar] = target;
    } else {
      uint8_t drop = (uint8_t)((smoothed[bar] - target + 2U) / 3U);
      if (drop == 0U) {
        drop = 1U;
      }
      smoothed[bar] -= drop;
    }
    frame.heights[bar] = smoothed[bar];
  }
  frame.fft_cycles = DWT->CYCCNT - start_cycles;
  (void)osMessageQueuePut(frames, &frame, 0U, 0U);
}

bool audio_spectrum_read(audio_spectrum_frame_t *frame) {
  bool updated = false;
  audio_spectrum_frame_t newest;
  while (osMessageQueueGet(frames, &newest, NULL, 0U) == osOK) {
    *frame = newest;
    updated = true;
  }
  return updated;
}
