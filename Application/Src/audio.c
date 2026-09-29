#include "audio.h"

#include <stdio.h>

#include "main.h"

#define AUDIO_FRAME_COUNT 512U
#define VOLUME_STEP_PERCENT 5

extern I2S_HandleTypeDef hi2s2;

/* Eight periods of a 64-sample sine wave, in interleaved left/right slots.
 * At the configured 47.619 kHz sample rate this is about 744 Hz. */
static const int16_t sine_samples[64] = {
    0,     882,   1756,  2613,  3444,  4243,  5000,  5710,  6364,  6957,  7483,
    7937,  8315,  8612,  8827,  8957,  9000,  8957,  8827,  8612,  8315,  7937,
    7483,  6957,  6364,  5710,  5000,  4243,  3444,  2613,  1756,  882,   0,
    -882,  -1756, -2613, -3444, -4243, -5000, -5710, -6364, -6957, -7483, -7937,
    -8315, -8612, -8827, -8957, -9000, -8957, -8827, -8612, -8315, -7937, -7483,
    -6957, -6364, -5710, -5000, -4243, -3444, -2613, -1756, -882,
};
static uint16_t audio_buffer[AUDIO_FRAME_COUNT * 2U];
static volatile uint8_t volume_percent = 25U;

static void fill_audio_frames(uint32_t first_frame, uint32_t frame_count) {
  const uint8_t gain = volume_percent;

  for (uint32_t frame = first_frame; frame < first_frame + frame_count;
       frame++) {
    int16_t sample = (int16_t)((int32_t)sine_samples[frame % 64U] * gain / 100);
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
