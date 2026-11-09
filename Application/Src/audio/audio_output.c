#include "audio/audio_output.h"

#include "main.h"
#include <stdatomic.h>
#include <string.h>

extern I2S_HandleTypeDef hi2s2;

/* 512 halfwords = 5.3 ms. Target measurements must confirm that the short
 * SRAM copy plus interrupt latency fits this margin. Decoding happens before
 * this check, in a separate staging buffer. */
#define AUDIO_COPY_MARGIN_SAMPLES 512U

static osMessageQueueId_t completed_halves;
static int16_t (*output)[AUDIO_OUTPUT_HALF_SAMPLES];
static atomic_bool callbacks_enabled;
static atomic_bool dma_error;
static bool started;
static bool output_paused;
static bool stop_failed;

_Static_assert(ATOMIC_BOOL_LOCK_FREE == 2,
               "DMA callback flags must be lock-free");

bool audio_output_init(void) {
  completed_halves = osMessageQueueNew(2U, sizeof(uint8_t), NULL);
  return completed_halves != NULL;
}

bool audio_output_start(int16_t samples[2][AUDIO_OUTPUT_HALF_SAMPLES]) {
  if (stop_failed) {
    return false;
  }
  output = samples;
  output_paused = false;
  atomic_store(&dma_error, false);
  atomic_store(&callbacks_enabled, true);
  started = true;
  if (HAL_I2S_Transmit_DMA(&hi2s2, (uint16_t *)samples,
                           2U * AUDIO_OUTPUT_HALF_SAMPLES) != HAL_OK) {
    /* Use the same stop path even after a partially failed start. */
    (void)audio_output_stop();
    return false;
  }
  HAL_GPIO_WritePin(AMP_SD_MODE_GPIO_Port, AMP_SD_MODE_Pin, GPIO_PIN_SET);
  if (atomic_load(&dma_error)) {
    HAL_GPIO_WritePin(AMP_SD_MODE_GPIO_Port, AMP_SD_MODE_Pin, GPIO_PIN_RESET);
    return false;
  }
  return true;
}

bool audio_output_stop(void) {
  HAL_GPIO_WritePin(AMP_SD_MODE_GPIO_Port, AMP_SD_MODE_Pin, GPIO_PIN_RESET);
  atomic_store(&callbacks_enabled, false);
  if (started) {
    stop_failed = HAL_I2S_DMAStop(&hi2s2) != HAL_OK;
    started = false;
  }
  /* HAL_DMA_Abort disables the stream, interrupts and pending DMA flags before
   * we discard old completion tokens. Never reset the queue while DMA runs. */
  if (!stop_failed) {
    (void)osMessageQueueReset(completed_halves);
  }
  return !stop_failed;
}

bool audio_output_pause(bool paused) {
  HAL_StatusTypeDef result =
      paused ? HAL_I2S_DMAPause(&hi2s2) : HAL_I2S_DMAResume(&hi2s2);
  HAL_GPIO_WritePin(AMP_SD_MODE_GPIO_Port, AMP_SD_MODE_Pin,
                    !paused && result == HAL_OK && !atomic_load(&dma_error)
                        ? GPIO_PIN_SET
                        : GPIO_PIN_RESET);
  if (atomic_load(&dma_error)) {
    HAL_GPIO_WritePin(AMP_SD_MODE_GPIO_Port, AMP_SD_MODE_Pin, GPIO_PIN_RESET);
  }
  output_paused = paused;
  return result == HAL_OK;
}

osStatus_t audio_output_wait(uint8_t *half, uint32_t timeout) {
  osStatus_t result = osMessageQueueGet(completed_halves, half, NULL, timeout);
  if (atomic_load(&dma_error)) {
    *half = AUDIO_OUTPUT_ERROR;
    return osOK;
  }
  return result;
}

bool audio_output_refill(uint8_t half, const int16_t *samples,
                         audio_output_refill_status_t *status) {
  /* Prevent task preemption during the short check-and-copy. Interrupts stay
   * enabled, and DMA continues transmitting the other half. */
  int32_t lock = osKernelLock();
  if (lock < 0) {
    return false;
  }
  uint32_t remaining = __HAL_DMA_GET_COUNTER(hi2s2.hdmatx);
  bool first_half_active = remaining > AUDIO_OUTPUT_HALF_SAMPLES;
  uint32_t until_boundary =
      first_half_active ? remaining - AUDIO_OUTPUT_HALF_SAMPLES : remaining;
  uint32_t queued = osMessageQueueGetCount(completed_halves);
  status->remaining_samples = remaining;
  status->queued_halves = queued;
  bool safe =
      !atomic_load(&dma_error) && queued == 0U &&
      (output_paused || until_boundary > AUDIO_COPY_MARGIN_SAMPLES) &&
      ((half == 0U && !first_half_active) || (half == 1U && first_half_active));
  if (safe) {
    memcpy(output[half], samples, AUDIO_OUTPUT_HALF_SAMPLES * sizeof(*samples));
  }
  if (osKernelRestoreLock(lock) < 0) {
    return false;
  }
  return safe;
}

/* DMA1 Stream4 has NVIC priority 5, permitting CMSIS queue calls in an ISR.
 * No decoding, SD access, logging or LVGL calls belong in these callbacks. */
static void audio_output_completed(uint8_t half) {
  if (atomic_load(&callbacks_enabled) &&
      osMessageQueuePut(completed_halves, &half, 0U, 0U) != osOK) {
    atomic_store(&dma_error, true);
    HAL_GPIO_WritePin(AMP_SD_MODE_GPIO_Port, AMP_SD_MODE_Pin, GPIO_PIN_RESET);
  }
}

void HAL_I2S_TxHalfCpltCallback(I2S_HandleTypeDef *hi2s) {
  if (hi2s == &hi2s2) {
    audio_output_completed(0U);
  }
}

void HAL_I2S_TxCpltCallback(I2S_HandleTypeDef *hi2s) {
  if (hi2s == &hi2s2) {
    audio_output_completed(1U);
  }
}

void HAL_I2S_ErrorCallback(I2S_HandleTypeDef *hi2s) {
  if (hi2s == &hi2s2 && atomic_load(&callbacks_enabled)) {
    atomic_store(&dma_error, true);
    HAL_GPIO_WritePin(AMP_SD_MODE_GPIO_Port, AMP_SD_MODE_Pin, GPIO_PIN_RESET);
  }
}
