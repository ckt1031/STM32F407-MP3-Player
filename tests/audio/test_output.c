#include "../../Application/Src/audio/audio_output.c"
#include "unity.h"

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
  TEST_ASSERT_TRUE(i2s == &hi2s2 && samples == (uint16_t *)pcm);
  TEST_ASSERT_TRUE(size == 2U * AUDIO_OUTPUT_HALF_SAMPLES);
  TEST_ASSERT_TRUE(atomic_load(&callbacks_enabled));
  TEST_ASSERT_TRUE(i2s->Init.AudioFreq == expected_sample_rate);
  ++start_calls;
  return start_result;
}
HAL_StatusTypeDef HAL_I2S_Init(I2S_HandleTypeDef *i2s) {
  TEST_ASSERT_TRUE(i2s == &hi2s2 && !started);
  TEST_ASSERT_TRUE(!atomic_load(&callbacks_enabled));
  TEST_ASSERT_TRUE(i2s->Init.AudioFreq == expected_sample_rate);
  return init_result;
}
HAL_StatusTypeDef HAL_I2S_DMAStop(I2S_HandleTypeDef *i2s) {
  TEST_ASSERT_TRUE(i2s == &hi2s2 && !atomic_load(&callbacks_enabled));
  TEST_ASSERT_TRUE(amplifier == GPIO_PIN_RESET);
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
  TEST_ASSERT_TRUE(capacity == 2U && size == 1U);
  return queue;
}
osStatus_t osMessageQueuePut(osMessageQueueId_t q, const void *item,
                             uint8_t priority, uint32_t timeout) {
  (void)q;
  (void)priority;
  TEST_ASSERT_TRUE(timeout == 0U);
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
  TEST_ASSERT_FALSE(locked);
  locked = true;
  return 0;
}
int32_t osKernelRestoreLock(int32_t lock) {
  TEST_ASSERT_TRUE(lock == 0 && locked);
  locked = false;
  return 0;
}

void setUp(void) {
  count = start_calls = 0U;
  locked = started = output_paused = stop_failed = false;
  atomic_store(&callbacks_enabled, false);
  atomic_store(&dma_error, false);
  amplifier = GPIO_PIN_RESET;
  speaker_enabled = true;
  start_result = init_result = stop_result = HAL_OK;
  expected_sample_rate = 48000U;
  dma.remaining = 0U;
  memset(pcm, 0, sizeof(pcm));
  TEST_ASSERT_TRUE(audio_output_init());
}
void tearDown(void) {}

static void test_refill_respects_dma_ownership_and_deadline(void) {
  TEST_ASSERT_TRUE(audio_output_start(pcm, expected_sample_rate));
  TEST_ASSERT_TRUE(amplifier == GPIO_PIN_SET);
  next_half[0] = 1234;
  uint8_t half;
  HAL_I2S_TxHalfCpltCallback(&hi2s2);
  TEST_ASSERT_TRUE(audio_output_wait(&half, 0U) == osOK && half == 0U);
  dma.remaining = AUDIO_OUTPUT_HALF_SAMPLES - 1000U;
  TEST_ASSERT_TRUE(audio_output_refill(half, next_half));
  TEST_ASSERT_TRUE(pcm[0][0] == 1234 && pcm[1][0] == 0);
  dma.remaining = AUDIO_OUTPUT_HALF_SAMPLES + 1000U;
  TEST_ASSERT_FALSE(audio_output_refill(0U, next_half)); /* DMA owns this half. */
  TEST_ASSERT_TRUE(audio_output_refill(1U, next_half));
  dma.remaining = 10U;
  TEST_ASSERT_FALSE(audio_output_refill(0U, next_half)); /* Too near the next boundary. */
}

static void test_pause_preserves_speaker_mute_and_allows_refill(void) {
  TEST_ASSERT_TRUE(audio_output_start(pcm, expected_sample_rate));
  dma.remaining = 10U;
  audio_output_set_speaker_enabled(false);
  TEST_ASSERT_TRUE(amplifier == GPIO_PIN_RESET);
  TEST_ASSERT_TRUE(audio_output_pause(true) && amplifier == GPIO_PIN_RESET);
  TEST_ASSERT_TRUE(audio_output_refill(0U, next_half)); /* Paused counter cannot advance. */
  TEST_ASSERT_TRUE(audio_output_pause(false) && amplifier == GPIO_PIN_RESET);
  audio_output_set_speaker_enabled(true);
  TEST_ASSERT_TRUE(amplifier == GPIO_PIN_SET);
}

static void test_overrun_mutes_and_stop_discards_late_callbacks(void) {
  TEST_ASSERT_TRUE(audio_output_start(pcm, expected_sample_rate));
  uint8_t half;
  HAL_I2S_TxHalfCpltCallback(&hi2s2);
  HAL_I2S_TxCpltCallback(&hi2s2);
  TEST_ASSERT_FALSE(audio_output_refill(0U, next_half)); /* Delayed by an entire half. */
  HAL_I2S_TxHalfCpltCallback(&hi2s2); /* Queue overflow is a playback error. */
  TEST_ASSERT_TRUE(amplifier == GPIO_PIN_RESET);
  TEST_ASSERT_TRUE(audio_output_wait(&half, 0U) == osError);
  TEST_ASSERT_TRUE(audio_output_stop() && count == 0U);
  HAL_I2S_TxCpltCallback(&hi2s2);
  TEST_ASSERT_TRUE(count == 0U);
}

static void test_hardware_error_mutes_and_allows_restart_at_other_rate(void) {
  uint8_t half;
  audio_output_set_speaker_enabled(false);
  TEST_ASSERT_TRUE(audio_output_start(pcm, expected_sample_rate));
  TEST_ASSERT_TRUE(amplifier == GPIO_PIN_RESET);
  HAL_I2S_ErrorCallback(&hi2s2);
  TEST_ASSERT_TRUE(audio_output_wait(&half, 0U) == osError);
  TEST_ASSERT_TRUE(audio_output_stop());
  audio_output_set_speaker_enabled(true);
  expected_sample_rate = 44100U;
  TEST_ASSERT_TRUE(audio_output_start(pcm, expected_sample_rate));
  TEST_ASSERT_TRUE(audio_output_stop());
}

static void test_failed_init_or_start_leaves_callbacks_disabled(void) {
  init_result = HAL_ERROR;
  unsigned int before_init_failure = start_calls;
  TEST_ASSERT_FALSE(audio_output_start(pcm, expected_sample_rate));
  TEST_ASSERT_TRUE(start_calls == before_init_failure && !started);
  TEST_ASSERT_TRUE(!atomic_load(&callbacks_enabled) && amplifier == GPIO_PIN_RESET);
  init_result = HAL_OK;
  start_result = HAL_ERROR;
  TEST_ASSERT_FALSE(audio_output_start(pcm, expected_sample_rate));
  TEST_ASSERT_TRUE(!atomic_load(&callbacks_enabled) && amplifier == GPIO_PIN_RESET);
}

static void test_failed_stop_prevents_buffer_reuse(void) {
  TEST_ASSERT_TRUE(audio_output_start(pcm, expected_sample_rate));
  stop_result = HAL_ERROR;
  TEST_ASSERT_FALSE(audio_output_stop());
  unsigned int before = start_calls;
  TEST_ASSERT_TRUE(!audio_output_start(pcm, expected_sample_rate) &&
         start_calls == before);
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_refill_respects_dma_ownership_and_deadline);
  RUN_TEST(test_pause_preserves_speaker_mute_and_allows_refill);
  RUN_TEST(test_overrun_mutes_and_stop_discards_late_callbacks);
  RUN_TEST(test_hardware_error_mutes_and_allows_restart_at_other_rate);
  RUN_TEST(test_failed_init_or_start_leaves_callbacks_disabled);
  RUN_TEST(test_failed_stop_prevents_buffer_reuse);
  return UNITY_END();
}
