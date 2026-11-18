#include "display/xpt2046.h"

#include "app_util.h"
#include "display/ili9341.h"
#include "display/spi1_bus.h"
#include "main.h"
#include <stdatomic.h>

/* The touch controller is separate from the LCD: it measures touch positions
 * and shares the serial clock/data wires, but has its own chip select. */
/* XPT2046 datasheet, control byte and differential input tables:
 *
 *   bit:   7    6 5 4     3       2       1 0
 *   field: S    A2:A0     MODE    SER/DFR  PD1:PD0
 *   X:     1     101       0         0       00     = 0xd0
 *   Y:     1     001       0         0       00     = 0x90
 *
 * S starts a conversion, A2:A0 selects the position channel, MODE=0
 * selects 12-bit conversion, and SER/DFR=0 selects the differential
 * reference. PD1:PD0=00 powers down between conversions and enables
 * PENIRQ after the conversion. During position conversion PENIRQ is
 * disabled, so the final pin read happens after the transfer completes. */
#define TOUCH_CMD_X 0xd0U
#define TOUCH_CMD_Y 0x90U
#define TOUCH_SAMPLES 5U
#define TOUCH_X_MIN 0U
#define TOUCH_X_MAX 4095U
#define TOUCH_Y_MIN 0U
#define TOUCH_Y_MAX 4095U

extern SPI_HandleTypeDef hspi1;

#ifndef XPT2046_REVERSED_DEFAULT
#define XPT2046_REVERSED_DEFAULT 0
#endif

/* Published by startup and read by EXTI; the ISR only wakes the UI task. */
static _Atomic(osThreadId_t) ui_task;
static bool reversed_orientation = XPT2046_REVERSED_DEFAULT;

/* Sorting five readings and taking the middle rejects isolated outliers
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

static HAL_StatusTypeDef read_filtered_axis(uint8_t command, uint16_t *raw,
                                            uint16_t *filtered) {
  /* Discard the first conversion after selecting an axis, then retain the
   * last raw reading and the median of the five subsequent readings. */
  uint16_t discarded;
  HAL_StatusTypeDef status = read_axis(command, &discarded);
  uint16_t samples[TOUCH_SAMPLES];
  for (size_t i = 0; status == HAL_OK && i < TOUCH_SAMPLES; ++i) {
    status = read_axis(command, &samples[i]);
  }
  if (status == HAL_OK) {
    *raw = samples[TOUCH_SAMPLES - 1U];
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

void xpt2046_toggle_orientation(void) {
  reversed_orientation = !reversed_orientation;
}

bool xpt2046_orientation_reversed(void) { return reversed_orientation; }

void xpt2046_set_task(osThreadId_t task) { atomic_store(&ui_task, task); }

void xpt2046_irq_handler(void) {
  osThreadId_t task = atomic_load(&ui_task);
  if (task != NULL) {
    (void)osThreadFlagsSet(task, TOUCH_IRQ_FLAG);
  }
}

HAL_StatusTypeDef xpt2046_poll(xpt2046_sample_t *sample) {
  sample->irq_active =
      HAL_GPIO_ReadPin(TOUCH_IRQ_GPIO_Port, TOUCH_IRQ_Pin) == GPIO_PIN_RESET;
  sample->pressed = false;
  if (!sample->irq_active) {
    return HAL_OK;
  }

  /* The UI task has finished any LCD transfer before switching SPI speed.
   * Select only touch while reading, then deselect it and restore LCD speed. */
  HAL_StatusTypeDef status = spi1_bus_set_prescaler(SPI_BAUDRATEPRESCALER_64);
  if (status != HAL_OK) {
    return status;
  }

  HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET);
  HAL_GPIO_WritePin(TOUCH_CS_GPIO_Port, TOUCH_CS_Pin, GPIO_PIN_RESET);
  status = read_filtered_axis(TOUCH_CMD_X, &sample->raw_x,
                              &sample->filtered_x);
  if (status == HAL_OK) {
    status = read_filtered_axis(TOUCH_CMD_Y, &sample->raw_y,
                                &sample->filtered_y);
  }
  HAL_GPIO_WritePin(TOUCH_CS_GPIO_Port, TOUCH_CS_Pin, GPIO_PIN_SET);
  HAL_StatusTypeDef restore =
      spi1_bus_set_prescaler(SPI_BAUDRATEPRESCALER_8);
  if (status == HAL_OK) {
    status = restore;
  }
  if (status != HAL_OK) {
    return status;
  }

  sample->x = scale_axis(sample->filtered_x, TOUCH_X_MIN, TOUCH_X_MAX,
                         ILI9341_WIDTH);
  sample->y = scale_axis(sample->filtered_y, TOUCH_Y_MIN, TOUCH_Y_MAX,
                         ILI9341_HEIGHT);
  if (!reversed_orientation) {
    sample->y = (int16_t)(ILI9341_HEIGHT - 1U - (uint16_t)sample->y);
  } else {
    sample->x = (int16_t)(ILI9341_WIDTH - 1U - (uint16_t)sample->x);
  }

  sample->sampled = true;
  sample->irq_active =
      HAL_GPIO_ReadPin(TOUCH_IRQ_GPIO_Port, TOUCH_IRQ_Pin) == GPIO_PIN_RESET;
  sample->pressed = sample->irq_active;
  return HAL_OK;
}
