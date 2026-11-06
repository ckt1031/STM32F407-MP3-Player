#include "audio/audio_output.h"

#include "main.h"
#include <stdatomic.h>

extern I2S_HandleTypeDef hi2s2;

#define AUDIO_CHANNELS 2U

static bool output_started;
static bool output_stop_failed;
static bool speaker_enabled = true;
static atomic_bool output_error;

_Static_assert(ATOMIC_BOOL_LOCK_FREE == 2,
               "I2S error flag must be lock-free in the interrupt handler");

bool audio_output_start(int16_t *samples, size_t frames) {
  if (samples == NULL || frames == 0U || frames > UINT16_MAX / AUDIO_CHANNELS ||
      output_stop_failed) {
    return false;
  }

  /* Set the amplifier before DMA can report an error. */
  atomic_store(&output_error, false);
  HAL_GPIO_WritePin(AMP_SD_MODE_GPIO_Port, AMP_SD_MODE_Pin,
                    speaker_enabled ? GPIO_PIN_SET : GPIO_PIN_RESET);
  output_started = true;
  /* HAL uses unsigned halfwords; preserve the signed PCM sample bits. */
  if (HAL_I2S_Transmit_DMA(&hi2s2, (uint16_t *)samples,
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

void audio_output_set_speaker_enabled(bool enabled) {
  speaker_enabled = enabled;
  HAL_GPIO_WritePin(AMP_SD_MODE_GPIO_Port, AMP_SD_MODE_Pin,
                    enabled && output_started && !atomic_load(&output_error)
                        ? GPIO_PIN_SET
                        : GPIO_PIN_RESET);
  /* An I2S error can interrupt the enable operation. */
  if (atomic_load(&output_error)) {
    HAL_GPIO_WritePin(AMP_SD_MODE_GPIO_Port, AMP_SD_MODE_Pin, GPIO_PIN_RESET);
  }
}

void HAL_I2S_ErrorCallback(I2S_HandleTypeDef *hi2s) {
  if (hi2s == &hi2s2) {
    atomic_store(&output_error, true);
    HAL_GPIO_WritePin(AMP_SD_MODE_GPIO_Port, AMP_SD_MODE_Pin, GPIO_PIN_RESET);
  }
}
