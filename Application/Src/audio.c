#include "audio.h"

#include <math.h>
#include <stdio.h>

#include "main.h"

#define AUDIO_FRAME_COUNT 512U
#define SINE_SAMPLE_COUNT 64U
#define SINE_AMPLITUDE 9000.0f
#define VOLUME_STEP_PERCENT 5

extern I2S_HandleTypeDef hi2s2;

/* One 64-sample period produces a roughly 744 Hz tone at the 47.619 kHz
 * I2S sample rate. The 9000-count amplitude leaves room for volume scaling. */
static int16_t sine_samples[SINE_SAMPLE_COUNT];
static uint16_t audio_buffer[AUDIO_FRAME_COUNT * 2U];
static volatile uint8_t volume_percent = 25U;

/* Generate the waveform once before starting DMA; callbacks only read it. */
static void generate_sine_samples(void) {
  for (uint32_t i = 0; i < SINE_SAMPLE_COUNT; i++) {
    /* Convert the sample position to radians within one full sine cycle. */
    float phase = 2.0f * M_PI * (float)i / (float)SINE_SAMPLE_COUNT;
    sine_samples[i] = (int16_t)lroundf(SINE_AMPLITUDE * sinf(phase));
  }
}

static void fill_audio_frames(uint32_t first_frame, uint32_t frame_count) {
  const uint8_t gain = volume_percent;

  for (uint32_t frame = first_frame; frame < first_frame + frame_count;
       frame++) {
    /* Repeat the period, scale it by volume, and send it to both channels. */
    int16_t sample =
        (int16_t)((int32_t)sine_samples[frame % SINE_SAMPLE_COUNT] * gain /
                  100);
    audio_buffer[2U * frame] = (uint16_t)sample;
    audio_buffer[2U * frame + 1U] = (uint16_t)sample;
  }
}

void HAL_I2S_TxHalfCpltCallback(I2S_HandleTypeDef *hi2s) {
  if (hi2s == &hi2s2) {
    fill_audio_frames(0U, AUDIO_FRAME_COUNT / 2U);
  }
}

void HAL_I2S_TxCpltCallback(I2S_HandleTypeDef *hi2s) {
  if (hi2s == &hi2s2) {
    fill_audio_frames(AUDIO_FRAME_COUNT / 2U, AUDIO_FRAME_COUNT / 2U);
  }
}

void audio_init(void) {
  generate_sine_samples();
  fill_audio_frames(0U, AUDIO_FRAME_COUNT);

  if (HAL_I2S_Transmit_DMA(&hi2s2, audio_buffer, AUDIO_FRAME_COUNT * 2U) !=
      HAL_OK) {
    printf("I2S DMA start failed: %08lx\r\n", (unsigned long)hi2s2.ErrorCode);
    Error_Handler();
  }
}

bool audio_adjust_volume(int32_t detents) {
  int32_t next_volume = (int32_t)volume_percent + detents * VOLUME_STEP_PERCENT;
  if (next_volume < 0) {
    next_volume = 0;
  } else if (next_volume > 100) {
    next_volume = 100;
  }

  if (next_volume == volume_percent) {
    return false;
  }
  volume_percent = (uint8_t)next_volume;
  return true;
}

uint8_t audio_get_volume(void) { return volume_percent; }

void audio_check_error(void) {
  if (HAL_I2S_GetError(&hi2s2) != HAL_I2S_ERROR_NONE) {
    printf("I2S DMA failed: %08lx\r\n", (unsigned long)hi2s2.ErrorCode);
    Error_Handler();
  }
}
