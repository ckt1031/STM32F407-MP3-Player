#include "display/xpt2046.h"

#include "app_util.h"
#include "display/ili9341.h"
#include "display/spi1_bus.h"
#include "main.h"
#include <stdatomic.h>
#include <stdio.h>

/* XPT2046 control byte:
 *
 * Bit:    7  6 5 4  3     2        1 0
 * Field:  S  A2:A0  MODE  SER/DFR  PD1:PD0
 * X:      1  1 0 1   0      0      0 0
 * Y:      1  0 0 1   0      0      0 0
 *
 * MODE = 0: 12-bit conversion
 * SER/DFR = 0: differential reference mode
 */
#define TOUCH_CMD_X 0b11010000U
#define TOUCH_CMD_Y 0b10010000U
/* Set PD0 to keep voltage applied to the touch layer between readings. */
#define TOUCH_KEEP_POWERED 0b0000001U

#define TOUCH_SAMPLES 7U
#define TOUCH_X_MIN 0U
#define TOUCH_X_MAX 4095U
#define TOUCH_Y_MIN 0U
#define TOUCH_Y_MAX 4095U

extern SPI_HandleTypeDef hspi1;

// Some XPT2046 boards have the touchscreen axes reversed.
#ifndef XPT2046_REVERSED_DEFAULT
#define XPT2046_REVERSED_DEFAULT 0
#endif

/* Published by startup and read by EXTI; the ISR only wakes the UI task. */
static _Atomic(osThreadId_t) ui_task;

/* Sorting seven readings and taking the middle rejects isolated outliers
 * without requiring a floating-point average. */
static uint16_t median(uint16_t values[TOUCH_SAMPLES]) {
  for (size_t i = 1; i < TOUCH_SAMPLES; ++i) {
    uint16_t value = values[i];
    size_t j = i;
    while (j > 0U && values[j - 1U] > value) {
      values[j] = values[j - 1U];
      --j;
    }
    values[j] = value;
  }
  return values[TOUCH_SAMPLES / 2U];
}

static HAL_StatusTypeDef read_axis(uint8_t command, uint16_t *raw) {
  /* Clock out an axis command and two dummy bytes while reading the result.
   * The 12-bit conversion is aligned by dropping the three trailing bits. */
  uint8_t tx[] = {command, 0U, 0U};
  uint8_t rx[sizeof(tx)];
  HAL_StatusTypeDef status =
      HAL_SPI_TransmitReceive(&hspi1, tx, rx, sizeof(tx), 100U);
  if (status == HAL_OK) {
    *raw = (uint16_t)((((uint16_t)rx[1] << 8) | rx[2]) >> 3);
  }
  return status;
}

static HAL_StatusTypeDef read_filtered_axis(uint8_t command, bool last_axis,
                                            uint16_t *filtered) {
  /* Discard the first reading while the axis settles. Clear PD0 on the last
   * Y conversion to restore the pen interrupt (PENIRQ) before reading it. */
  uint8_t powered_command = command | TOUCH_KEEP_POWERED;
  uint16_t discarded;
  HAL_StatusTypeDef status = read_axis(powered_command, &discarded);
  uint16_t samples[TOUCH_SAMPLES];
  for (size_t i = 0; status == HAL_OK && i < TOUCH_SAMPLES; ++i) {
    uint8_t sample_command =
        last_axis && i == TOUCH_SAMPLES - 1U ? command : powered_command;
    status = read_axis(sample_command, &samples[i]);
  }
  if (status == HAL_OK) {
    *filtered = median(samples);
  }
  return status;
}

static int16_t scale_axis(uint16_t raw, uint16_t minimum, uint16_t maximum,
                          int16_t pixels) {
  /* Clamp to the configured calibration endpoints, then map them to
   * pixel coordinates 0 through pixels - 1 using integer arithmetic. */
  if (raw < minimum) {
    raw = minimum;
  } else if (raw > maximum) {
    raw = maximum;
  }
  return (int16_t)((uint32_t)(raw - minimum) * (uint32_t)(pixels - 1) /
                   (maximum - minimum));
}

void xpt2046_init(void) {
  HAL_GPIO_WritePin(TOUCH_CS_GPIO_Port, TOUCH_CS_Pin, GPIO_PIN_SET);
}

void xpt2046_set_task(osThreadId_t task) { atomic_store(&ui_task, task); }

void xpt2046_irq_handler(void) {
  osThreadId_t task = atomic_load(&ui_task);
  if (task != NULL) {
    (void)osThreadFlagsSet(task, TOUCH_IRQ_FLAG);
  }
}

HAL_StatusTypeDef xpt2046_poll(xpt2046_sample_t *sample) {
  sample->pressed = false;
  sample->irq_active = false;
  if (HAL_GPIO_ReadPin(TOUCH_IRQ_GPIO_Port, TOUCH_IRQ_Pin) == GPIO_PIN_SET) {
    return HAL_OK;
  }
  sample->irq_active = true;

  /*
   * The UI task has finished any LCD transfer before switching SPI speed.
   * Select only touch while reading, then deselect it and restore LCD speed.
   *
   * At 84 MHz PCLK2, /64 gives a 1.3125 MHz clock and meets the
   * XPT2046's 200 ns minimum DCLK high and low times.
   */
  HAL_StatusTypeDef status = spi1_bus_set_prescaler(SPI_BAUDRATEPRESCALER_64);
  if (status != HAL_OK) {
    return status;
  }

  // Chip select the touchscreen and deselect the LCD to avoid bus contention.
  HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET);
  HAL_GPIO_WritePin(TOUCH_CS_GPIO_Port, TOUCH_CS_Pin, GPIO_PIN_RESET);

  uint16_t x;
  uint16_t y;
  status = read_filtered_axis(TOUCH_CMD_X, false, &x);
  if (status == HAL_OK) {
    status = read_filtered_axis(TOUCH_CMD_Y, true, &y);
  }

  // Deselect the touchscreen and reselect the LCD before restoring SPI speed.
  HAL_GPIO_WritePin(TOUCH_CS_GPIO_Port, TOUCH_CS_Pin, GPIO_PIN_SET);
  HAL_StatusTypeDef restore = spi1_bus_set_prescaler(SPI_BAUDRATEPRESCALER_8);
  if (status == HAL_OK) {
    status = restore;
  }
  if (status != HAL_OK) {
    return status;
  }

  /* A lift-off during conversion makes the ADC values meaningless as a
   * position. Keep the last coordinate sampled while the pen was down so the
   * release snapshot retains the last position observed before lift-off. */
  bool pressed =
      HAL_GPIO_ReadPin(TOUCH_IRQ_GPIO_Port, TOUCH_IRQ_Pin) == GPIO_PIN_RESET;
  sample->irq_active = pressed;
  if (!pressed) {
    return HAL_OK;
  }

  sample->x = scale_axis(x, TOUCH_X_MIN, TOUCH_X_MAX, ILI9341_WIDTH);
  sample->y = scale_axis(y, TOUCH_Y_MIN, TOUCH_Y_MAX, ILI9341_HEIGHT);
  if (XPT2046_REVERSED_DEFAULT) {
    sample->x = (int16_t)(ILI9341_WIDTH - 1U - (uint16_t)sample->x);
  } else {
    sample->y = (int16_t)(ILI9341_HEIGHT - 1U - (uint16_t)sample->y);
  }

  sample->pressed = true;
  return HAL_OK;
}
