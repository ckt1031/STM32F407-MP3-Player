#include "../../Application/Src/audio/audio_output.c"
#include <assert.h>
#include <stdio.h>

static DMA_HandleTypeDef dma;
I2S_HandleTypeDef hi2s2 = {.hdmatx = &dma};
static GPIO_PinState amplifier;
static HAL_StatusTypeDef start_result = HAL_OK;
static HAL_StatusTypeDef init_result = HAL_OK;
static HAL_StatusTypeDef stop_result = HAL_OK;
static bool locked;
static uint8_t queue[2];
static uint32_t count;
static unsigned int start_calls;
static uint32_t expected_sample_rate = 48000U;
static int16_t pcm[2][AUDIO_OUTPUT_HALF_SAMPLES];
static int16_t next_half[AUDIO_OUTPUT_HALF_SAMPLES];

void HAL_GPIO_WritePin(void *port, uint16_t pin, GPIO_PinState value) {
  (void)port;
  (void)pin;
  amplifier = value;
}
HAL_StatusTypeDef HAL_I2S_Transmit_DMA(I2S_HandleTypeDef *i2s,
                                       uint16_t *samples, uint16_t size) {
  assert(i2s == &hi2s2 && samples == (uint16_t *)pcm);
  assert(size == 2U * AUDIO_OUTPUT_HALF_SAMPLES);
  assert(atomic_load(&callbacks_enabled));
  assert(i2s->Init.AudioFreq == expected_sample_rate);
  ++start_calls;
  return start_result;
}
HAL_StatusTypeDef HAL_I2S_Init(I2S_HandleTypeDef *i2s) {
  assert(i2s == &hi2s2 && !started);
  assert(!atomic_load(&callbacks_enabled));
  assert(i2s->Init.AudioFreq == expected_sample_rate);
  return init_result;
}
HAL_StatusTypeDef HAL_I2S_DMAStop(I2S_HandleTypeDef *i2s) {
  assert(i2s == &hi2s2 && !atomic_load(&callbacks_enabled));
  assert(amplifier == GPIO_PIN_RESET);
  /* A callback during abort must not publish a stale completion. */
  HAL_I2S_TxCpltCallback(i2s);
  return stop_result;
}
HAL_StatusTypeDef HAL_I2S_DMAPause(I2S_HandleTypeDef *i2s) {
  (void)i2s;
  return HAL_OK;
}
HAL_StatusTypeDef HAL_I2S_DMAResume(I2S_HandleTypeDef *i2s) {
  (void)i2s;
  return HAL_OK;
}

osMessageQueueId_t osMessageQueueNew(uint32_t capacity, uint32_t size,
                                     const void *attr) {
  (void)attr;
  assert(capacity == 2U && size == 1U);
  return queue;
}
osStatus_t osMessageQueuePut(osMessageQueueId_t q, const void *item,
                             uint8_t priority, uint32_t timeout) {
  (void)q;
  (void)priority;
  assert(timeout == 0U);
  if (count == 2U)
    return osErrorResource;
  queue[count++] = *(const uint8_t *)item;
  return osOK;
}
osStatus_t osMessageQueueGet(osMessageQueueId_t q, void *item,
                             uint8_t *priority, uint32_t timeout) {
  (void)q;
  (void)priority;
  (void)timeout;
  if (count == 0U)
    return osErrorTimeout;
  *(uint8_t *)item = queue[0];
  queue[0] = queue[1];
  --count;
  return osOK;
}
osStatus_t osMessageQueueReset(osMessageQueueId_t q) {
  (void)q;
  count = 0;
  return osOK;
}
uint32_t osMessageQueueGetCount(osMessageQueueId_t q) {
  (void)q;
  return count;
}
int32_t osKernelLock(void) {
  assert(!locked);
  locked = true;
  return 0;
}
int32_t osKernelRestoreLock(int32_t lock) {
  assert(lock == 0 && locked);
  locked = false;
  return 0;
}

int main(void) {
  assert(audio_output_init());
  assert(audio_output_start(pcm, expected_sample_rate));
  assert(amplifier == GPIO_PIN_SET);
  next_half[0] = 1234;
  uint8_t half;
  audio_output_refill_status_t refill_status = {0};
  HAL_I2S_TxHalfCpltCallback(&hi2s2);
  assert(audio_output_wait(&half, 0U) == osOK && half == 0U);
  dma.remaining = AUDIO_OUTPUT_HALF_SAMPLES - 1000U;
  assert(audio_output_refill(half, next_half, &refill_status));
  assert(refill_status.remaining_samples == dma.remaining &&
         refill_status.queued_halves == 0U);
  assert(pcm[0][0] == 1234 && pcm[1][0] == 0);
  dma.remaining = AUDIO_OUTPUT_HALF_SAMPLES + 1000U;
  assert(!audio_output_refill(0U, next_half,
                              &refill_status)); /* DMA owns this half. */
  assert(audio_output_refill(1U, next_half, &refill_status));
  dma.remaining = 10U;
  assert(!audio_output_refill(
      0U, next_half, &refill_status)); /* Too near the next boundary. */
  audio_output_set_speaker_enabled(false);
  assert(amplifier == GPIO_PIN_RESET);
  assert(audio_output_pause(true) && amplifier == GPIO_PIN_RESET);
  assert(audio_output_refill(
      0U, next_half, &refill_status)); /* Paused counter cannot advance. */
  assert(audio_output_pause(false) && amplifier == GPIO_PIN_RESET);
  audio_output_set_speaker_enabled(true);
  assert(amplifier == GPIO_PIN_SET);
  HAL_I2S_TxHalfCpltCallback(&hi2s2);
  HAL_I2S_TxCpltCallback(&hi2s2);
  assert(!audio_output_refill(0U, next_half,
                              &refill_status)); /* Delayed by an entire half. */
  HAL_I2S_TxHalfCpltCallback(&hi2s2); /* Queue overflow is a playback error. */
  assert(amplifier == GPIO_PIN_RESET);
  assert(audio_output_wait(&half, 0U) == osOK && half == AUDIO_OUTPUT_ERROR);
  assert(audio_output_stop() && count == 0U);
  HAL_I2S_TxCpltCallback(&hi2s2);
  assert(count == 0U);
  audio_output_set_speaker_enabled(false);
  assert(audio_output_start(pcm, expected_sample_rate));
  assert(amplifier == GPIO_PIN_RESET);
  HAL_I2S_ErrorCallback(&hi2s2);
  assert(audio_output_wait(&half, 0U) == osOK && half == AUDIO_OUTPUT_ERROR);
  assert(audio_output_stop());
  audio_output_set_speaker_enabled(true);
  expected_sample_rate = 44100U;
  assert(audio_output_start(pcm, expected_sample_rate));
  assert(audio_output_stop());
  expected_sample_rate = 48000U;
  init_result = HAL_ERROR;
  unsigned int before_init_failure = start_calls;
  assert(!audio_output_start(pcm, expected_sample_rate));
  assert(start_calls == before_init_failure && !started);
  assert(!atomic_load(&callbacks_enabled) && amplifier == GPIO_PIN_RESET);
  init_result = HAL_OK;
  start_result = HAL_ERROR;
  assert(!audio_output_start(pcm, expected_sample_rate));
  assert(!atomic_load(&callbacks_enabled) && amplifier == GPIO_PIN_RESET);
  start_result = HAL_OK;
  assert(audio_output_start(pcm, expected_sample_rate));
  stop_result = HAL_ERROR;
  assert(!audio_output_stop());
  unsigned int before = start_calls;
  assert(!audio_output_start(pcm, expected_sample_rate) &&
         start_calls == before);
  puts("Audio output: callbacks, half ownership, deadlines, pause, errors and "
       "stop checks passed");
}
