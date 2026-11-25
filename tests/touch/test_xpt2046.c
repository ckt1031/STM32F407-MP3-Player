#include "display/xpt2046.h"
#include "main.h"
#include "unity.h"
#include <stdbool.h>
#include <stdint.h>

SPI_HandleTypeDef hspi1;

static bool irq_down_at_entry;
static bool irq_down_after_conversion;
static unsigned irq_reads;
static uint16_t raw_x;
static uint16_t raw_y;
static unsigned spi_calls;
static unsigned prescaler_64_calls;
static unsigned prescaler_8_calls;

GPIO_PinState HAL_GPIO_ReadPin(GPIO_TypeDef *port, uint16_t pin) {
  (void)port;
  if (pin != TOUCH_IRQ_Pin) {
    return GPIO_PIN_SET;
  }
  bool down =
      irq_reads++ == 0U ? irq_down_at_entry : irq_down_after_conversion;
  return down ? GPIO_PIN_RESET : GPIO_PIN_SET;
}

void HAL_GPIO_WritePin(GPIO_TypeDef *port, uint16_t pin, GPIO_PinState state) {
  (void)port;
  (void)pin;
  (void)state;
}

HAL_StatusTypeDef HAL_SPI_TransmitReceive(SPI_HandleTypeDef *spi,
                                          const uint8_t *tx, uint8_t *rx,
                                          uint16_t size, uint32_t timeout) {
  (void)spi;
  (void)size;
  (void)timeout;
  ++spi_calls;
  uint16_t raw = (tx[0] & 0x70U) == 0x50U ? raw_x : raw_y;
  uint16_t encoded = (uint16_t)(raw << 3);
  rx[0] = 0U;
  rx[1] = (uint8_t)(encoded >> 8);
  rx[2] = (uint8_t)encoded;
  return HAL_OK;
}

HAL_StatusTypeDef spi1_bus_set_prescaler(uint32_t prescaler) {
  if (prescaler == SPI_BAUDRATEPRESCALER_64) {
    ++prescaler_64_calls;
  } else if (prescaler == SPI_BAUDRATEPRESCALER_8) {
    ++prescaler_8_calls;
  }
  return HAL_OK;
}

uint32_t osThreadFlagsSet(osThreadId_t thread, uint32_t flags) {
  (void)thread;
  return flags;
}

void setUp(void) {
  irq_down_at_entry = true;
  irq_down_after_conversion = true;
  irq_reads = 0U;
  raw_x = 2048U;
  raw_y = 2048U;
  spi_calls = 0U;
  prescaler_64_calls = 0U;
  prescaler_8_calls = 0U;
}

void tearDown(void) {}

static void test_release_keeps_last_pressed_coordinate(void) {
  xpt2046_sample_t sample = {.x = 7, .y = 9};

  TEST_ASSERT_EQUAL(HAL_OK, xpt2046_poll(&sample));
  TEST_ASSERT_TRUE(sample.pressed);
  TEST_ASSERT_EQUAL_INT16(119, sample.x);
  TEST_ASSERT_EQUAL_INT16(160, sample.y);
  TEST_ASSERT_EQUAL_UINT(16U, spi_calls);
  TEST_ASSERT_EQUAL_UINT(1U, prescaler_64_calls);
  TEST_ASSERT_EQUAL_UINT(1U, prescaler_8_calls);

  raw_x = 4095U;
  raw_y = 0U;
  irq_reads = 0U;
  spi_calls = 0U;
  TEST_ASSERT_EQUAL(HAL_OK, xpt2046_poll(&sample));
  TEST_ASSERT_TRUE(sample.pressed);
  TEST_ASSERT_EQUAL_INT16(239, sample.x);
  TEST_ASSERT_EQUAL_INT16(319, sample.y);

  irq_down_after_conversion = false;
  raw_x = 0U;
  raw_y = 4095U;
  irq_reads = 0U;
  spi_calls = 0U;
  TEST_ASSERT_EQUAL(HAL_OK, xpt2046_poll(&sample));
  TEST_ASSERT_FALSE(sample.pressed);
  TEST_ASSERT_EQUAL_INT16(239, sample.x);
  TEST_ASSERT_EQUAL_INT16(319, sample.y);
  TEST_ASSERT_EQUAL_UINT(16U, spi_calls);

  irq_down_at_entry = false;
  irq_reads = 0U;
  spi_calls = 0U;
  TEST_ASSERT_EQUAL(HAL_OK, xpt2046_poll(&sample));
  TEST_ASSERT_FALSE(sample.pressed);
  TEST_ASSERT_EQUAL_INT16(239, sample.x);
  TEST_ASSERT_EQUAL_INT16(319, sample.y);
  TEST_ASSERT_EQUAL_UINT(0U, spi_calls);
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_release_keeps_last_pressed_coordinate);
  return UNITY_END();
}
