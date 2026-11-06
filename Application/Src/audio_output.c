#include "audio_output.h"

#include "main.h"

extern I2S_HandleTypeDef hi2s2;

#define AUDIO_CHANNELS 2U

static bool output_started;
static bool output_stop_failed;

bool audio_output_start(uint16_t *samples, size_t frames) {
  if (samples == NULL || frames == 0U || frames > UINT16_MAX / AUDIO_CHANNELS ||
      output_stop_failed) {
    return false;
  }

  /* Release shutdown before DMA can report an error. */
  HAL_GPIO_WritePin(AMP_SD_MODE_GPIO_Port, AMP_SD_MODE_Pin, GPIO_PIN_SET);
  output_started = true;
  if (HAL_I2S_Transmit_DMA(&hi2s2, samples,
                           (uint16_t)(frames * AUDIO_CHANNELS)) != HAL_OK) {
    output_started = false;
    HAL_GPIO_WritePin(AMP_SD_MODE_GPIO_Port, AMP_SD_MODE_Pin, GPIO_PIN_RESET);
    return false;
  }
  return true;
}

bool audio_output_stop(void) {
  HAL_GPIO_WritePin(AMP_SD_MODE_GPIO_Port, AMP_SD_MODE_Pin, GPIO_PIN_RESET);
  if (output_started) {
    output_stop_failed = HAL_I2S_DMAStop(&hi2s2) != HAL_OK;
    output_started = false;
  }
  return !output_stop_failed;
}

void HAL_I2S_ErrorCallback(I2S_HandleTypeDef *hi2s) {
  if (hi2s == &hi2s2) {
    HAL_GPIO_WritePin(AMP_SD_MODE_GPIO_Port, AMP_SD_MODE_Pin, GPIO_PIN_RESET);
  }
}
