#include "lcd.h"

#include "cmsis_os2.h"
#include "lvgl.h"
#include "main.h"
#include "stm32f4xx_hal.h"
#include <stdatomic.h>
#include <stdio.h>

/* LVGL turns labels and other UI objects into pixels. ILI9341 controls the LCD.
 * LVGL's ILI9341 driver selects where those pixels go using LCD commands.
 * This file sends those bytes over SPI: short commands by polling, pixels by
 * DMA. CS selects the LCD. DCX acts like a character LCD's RS: 0 = command, 1 =
 * data. The UI task is a loop scheduled by FreeRTOS. It runs LVGL and starts
 * transfers. Interrupts report completion so that loop can continue safely.
 */

#define LCD_H_RES 240
#define LCD_V_RES 320
#define LCD_DRAW_LINES 10
#define BUS_SPI1_POLL_TIMEOUT 0x1000U
#define LCD_DMA_TIMEOUT_MS 1000U

#define LCD_TOUCH_PERIOD_MS 10U
#define LCD_REFRESH_PERIOD_MS 20U

// PCLK2 is 84 MHz: touch uses 1.3125 MHz.
#define TOUCH_SPI_PRESCALER SPI_BAUDRATEPRESCALER_64

#define TOUCH_X_MIN 200U
#define TOUCH_X_MAX 3900U
#define TOUCH_Y_MIN 200U
#define TOUCH_Y_MAX 3900U
#define TOUCH_CMD_X 0xD0U
#define TOUCH_CMD_Y 0x90U
#define TOUCH_SAMPLE_COUNT 5U

/* RGB565 = 5 red + 6 green + 5 blue bits: 2 bytes per pixel.
 * Two 10-row strips use 9,600 bytes. A full frame would need 153,600.
 * LVGL draws into one while DMA reads the other. Keep both in SRAM, not CCM:
 * the F407's DMA cannot access CCM. SPI DMA uses normal mode, not hardware A/B.
 */
_Alignas(LV_DRAW_BUF_ALIGN) static uint8_t
    lcd_draw_buffer[2][LCD_H_RES * LCD_DRAW_LINES * 2];

// The UI task tracks whether a transfer still needs to be waited for.
// The semaphore holds one completion notification from the IRQ until consumed.
// The IRQ publishes its result atomically; the semaphore handles waiting.
static osSemaphoreId_t lcd_dma_done;
static bool lcd_dma_pending;
static _Atomic HAL_StatusTypeDef lcd_dma_status;
static lcd_touch_sample_t touch_sample;

_Static_assert(__atomic_always_lock_free(sizeof(lcd_dma_status), 0),
               "LCD DMA status must be lock-free in the interrupt handler");

// CubeMX configures SPI1 and its TX DMA. This module owns LCD transactions.
extern SPI_HandleTypeDef hspi1;

static uint32_t lcd_ms_to_ticks(uint32_t ms) {
  return (uint32_t)(((uint64_t)ms * osKernelGetTickFreq() + 999U) / 1000U);
}

// DMA still reads the pixel buffer after the send call returns. Wait before
// reuse or another LCD command. The semaphore blocks the task instead of
// busy-polling.
static void lcd_wait_transfer(void) {
  if (!lcd_dma_pending) {
    return;
  }

  osStatus_t status =
      osSemaphoreAcquire(lcd_dma_done, lcd_ms_to_ticks(LCD_DMA_TIMEOUT_MS));
  lcd_dma_pending = false;
  HAL_StatusTypeDef dma_status = lcd_dma_status;
  if (status != osOK || dma_status != HAL_OK) {
    // Stop the transfer before deselecting the LCD. Recovery is fatal here.
    HAL_StatusTypeDef abort_status = HAL_SPI_Abort(&hspi1);
    HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET);
    printf("LCD DMA failed: wait=%d, transfer=%d, abort=%d\r\n", (int)status,
           (int)dma_status, (int)abort_status);
    Error_Handler();
  }
}
// "Flush" means sending drawn pixels from RAM to the LCD.
// LVGL calls this before reusing a buffer that may still be sending.
// In LVGL 9.6, returning from this callback marks that flush as finished.
static void lcd_flush_wait(lv_display_t *disp) {
  (void)disp;
  lcd_wait_transfer();
}

// Keep IRQ work short: deselect, record the result, wake the UI task.
// NVIC priority must be numerically >= 5 to call FreeRTOS through CMSIS.
static void lcd_dma_complete(HAL_StatusTypeDef status) {
  HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET);
  lcd_dma_status = status;
  if (osSemaphoreRelease(lcd_dma_done) != osOK) {
    lcd_dma_status = HAL_ERROR;
  }
}

// DMA done alone need not mean wire idle. In normal mode, HAL waits for SPI's
// last bit before this success callback, so releasing CS here is safe.
// HAL calls these completion/error functions from its interrupt handlers.
void HAL_SPI_TxCpltCallback(SPI_HandleTypeDef *hspi) {
  if (hspi == &hspi1) {
    lcd_dma_complete(HAL_OK);
  }
}

void HAL_SPI_ErrorCallback(SPI_HandleTypeDef *hspi) {
  if (hspi == &hspi1) {
    lcd_dma_complete(HAL_ERROR);
  }
}

// SPI1 is 8-bit: HAL's uint16_t count is bytes, so split larger writes.
static HAL_StatusTypeDef lcd_spi_write(const uint8_t *data, size_t size) {
  while (size > 0) {
    uint16_t count = size > UINT16_MAX ? UINT16_MAX : (uint16_t)size;
    HAL_StatusTypeDef status =
        HAL_SPI_Transmit(&hspi1, data, count, BUS_SPI1_POLL_TIMEOUT);
    if (status != HAL_OK) {
      return status;
    }
    data += count;
    size -= count;
  }
  return HAL_OK;
}

// UI task only, with DMA complete and both chip selects high. HAL disables
// SPI before applying the new speed; all other CubeMX settings are retained.
static void lcd_spi_set_prescaler(uint32_t prescaler) {
  hspi1.Init.BaudRatePrescaler = prescaler;
  if (HAL_SPI_Init(&hspi1) != HAL_OK) {
    Error_Handler();
  }
}

static uint16_t touch_read_axis(uint8_t command) {
  uint8_t tx[3] = {command, 0, 0};
  uint8_t rx[3];
  HAL_StatusTypeDef status = HAL_SPI_TransmitReceive(&hspi1, tx, rx, sizeof(tx),
                                                     BUS_SPI1_POLL_TIMEOUT);
  if (status != HAL_OK) {
    HAL_GPIO_WritePin(TOUCH_CS_GPIO_Port, TOUCH_CS_Pin, GPIO_PIN_SET);
    Error_Handler();
  }
  // Combine the response bytes and discard the three trailing padding bits.
  return (uint16_t)((((uint16_t)rx[1] << 8) | rx[2]) >> 3);
}

/* Reject up to two outliers in each five-conversion batch. */
static uint16_t touch_median(uint16_t samples[TOUCH_SAMPLE_COUNT]) {
  for (size_t i = 1; i < TOUCH_SAMPLE_COUNT; ++i) {
    uint16_t value = samples[i];
    size_t j = i;
    while (j > 0 && samples[j - 1] > value) {
      samples[j] = samples[j - 1];
      --j;
    }
    samples[j] = value;
  }
  return samples[TOUCH_SAMPLE_COUNT / 2U];
}

static uint16_t touch_read_filtered_axis(uint8_t command, uint16_t *raw) {
  uint16_t samples[TOUCH_SAMPLE_COUNT];
  /* Discard the first conversion after each axis switch for settling. */
  (void)touch_read_axis(command);
  for (size_t i = 0; i < TOUCH_SAMPLE_COUNT; ++i) {
    samples[i] = touch_read_axis(command);
  }
  /* Retain an unfiltered conversion for the diagnostic screen. */
  *raw = samples[TOUCH_SAMPLE_COUNT - 1U];
  return touch_median(samples);
}

// Clamp the filtered reading to the calibration range, then map it to pixels.
static int32_t touch_scale(uint16_t raw, uint16_t min, uint16_t max,
                           int32_t pixels) {
  if (raw < min)
    raw = min;
  if (raw > max)
    raw = max;
  return (int32_t)(raw - min) * (pixels - 1) / (max - min);
}

static void touch_read(lv_indev_t *indev, lv_indev_data_t *data) {
  (void)indev;
  data->state = LV_INDEV_STATE_RELEASED;
  touch_sample.pressed = false;
  touch_sample.irq_active =
      HAL_GPIO_ReadPin(TOUCH_IRQ_GPIO_Port, TOUCH_IRQ_Pin) == GPIO_PIN_RESET;
  if (!touch_sample.irq_active) {
    return;
  }

  lcd_wait_transfer();
  uint32_t lcd_prescaler = hspi1.Init.BaudRatePrescaler;
  lcd_spi_set_prescaler(TOUCH_SPI_PRESCALER);
  HAL_GPIO_WritePin(TOUCH_CS_GPIO_Port, TOUCH_CS_Pin, GPIO_PIN_RESET);
  uint16_t x = touch_read_filtered_axis(TOUCH_CMD_X, &touch_sample.raw_x);
  uint16_t y = touch_read_filtered_axis(TOUCH_CMD_Y, &touch_sample.raw_y);
  HAL_GPIO_WritePin(TOUCH_CS_GPIO_Port, TOUCH_CS_Pin, GPIO_PIN_SET);
  lcd_spi_set_prescaler(lcd_prescaler);
  touch_sample.filtered_x = x;
  touch_sample.filtered_y = y;
  touch_sample.irq_active =
      HAL_GPIO_ReadPin(TOUCH_IRQ_GPIO_Port, TOUCH_IRQ_Pin) == GPIO_PIN_RESET;
  if (touch_sample.irq_active) {
    /* The panel reports raw X from right to left; raw Y increases downward. */
    data->point.x =
        LCD_H_RES - 1 - touch_scale(x, TOUCH_X_MIN, TOUCH_X_MAX, LCD_H_RES);
    data->point.y = touch_scale(y, TOUCH_Y_MIN, TOUCH_Y_MAX, LCD_V_RES);
    data->state = LV_INDEV_STATE_PRESSED;
    touch_sample.x = data->point.x;
    touch_sample.y = data->point.y;
    touch_sample.sampled = true;
    touch_sample.pressed = true;
  }
}

lcd_touch_sample_t lcd_touch_get_sample(void) { return touch_sample; }

// LVGL calls this for settings such as the destination row/column range.
// HAL polls SPI flags and feeds each byte. Simple for short command sequences.
static void lcd_send_cmd(lv_display_t *disp, const uint8_t *cmd,
                         size_t cmd_size, const uint8_t *param,
                         size_t param_size) {
  (void)disp;
  lcd_wait_transfer();
  // Keep CS low across command and parameters. DCX changes their meaning.
  HAL_GPIO_WritePin(LCD_DCX_GPIO_Port, LCD_DCX_Pin, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_RESET);
  HAL_StatusTypeDef status = lcd_spi_write(cmd, cmd_size);
  if (status == HAL_OK && param_size > 0) {
    HAL_GPIO_WritePin(LCD_DCX_GPIO_Port, LCD_DCX_Pin, GPIO_PIN_SET);
    status = lcd_spi_write(param, param_size);
  }
  /* Release CS even if a transfer fails. */
  HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET);
  if (status != HAL_OK) {
    printf("LCD SPI transfer failed: %d\r\n", (int)status);
    Error_Handler();
  }
}

// After selecting an area, LVGL calls this with the memory-write command and
// pixels. Start DMA and return so the CPU can draw the next strip while SPI
// sends this one. CS stays low until the completion/error interrupt ends the
// transaction.
static void lcd_send_color(lv_display_t *disp, const uint8_t *cmd,
                           size_t cmd_size, uint8_t *param, size_t param_size) {
  (void)disp;
  lcd_wait_transfer();
  if (param_size == 0 || param_size > UINT16_MAX) {
    Error_Handler();
    return;
  }
  HAL_GPIO_WritePin(LCD_DCX_GPIO_Port, LCD_DCX_Pin, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_RESET);
  HAL_StatusTypeDef status = lcd_spi_write(cmd, cmd_size);
  if (status == HAL_OK) {
    HAL_GPIO_WritePin(LCD_DCX_GPIO_Port, LCD_DCX_Pin, GPIO_PIN_SET);
    lcd_dma_status = HAL_OK;
    // Publish before starting: the IRQ may run before the HAL call returns.
    lcd_dma_pending = true;
    // DMA advances through RAM, writing each byte to the same SPI data
    // register.
    status = HAL_SPI_Transmit_DMA(&hspi1, param, (uint16_t)param_size);
  }
  if (status != HAL_OK) {
    // A failed start gives us no completion to wait for.
    lcd_dma_pending = false;
    HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET);
    printf("LCD DMA start failed: %d\r\n", (int)status);
    Error_Handler();
  }
}

// Call once in the UI task, after CubeMX setup and scheduler startup.
void lcd_init(void) {
  // Capacity 1, initial count 0. Release adds a notification, acquire consumes
  // it. If the IRQ finishes before we wait, its notification is kept here.
  lcd_dma_done = osSemaphoreNew(1, 0, NULL);
  if (lcd_dma_done == NULL) {
    Error_Handler();
    return;
  }
  // Hold active-low reset, then allow startup time before sending commands.
  HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET);
  HAL_GPIO_WritePin(LCD_DCX_GPIO_Port, LCD_DCX_Pin, GPIO_PIN_SET);
  HAL_GPIO_WritePin(LCD_RESET_GPIO_Port, LCD_RESET_Pin, GPIO_PIN_RESET);
  lv_delay_ms(100);
  HAL_GPIO_WritePin(LCD_RESET_GPIO_Port, LCD_RESET_Pin, GPIO_PIN_SET);
  lv_delay_ms(100);

  HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET);
  HAL_GPIO_WritePin(LCD_DCX_GPIO_Port, LCD_DCX_Pin, GPIO_PIN_SET);
  HAL_GPIO_WritePin(TOUCH_CS_GPIO_Port, TOUCH_CS_Pin, GPIO_PIN_SET);

  printf("Initialized LCD display pins\r\n");

  // LVGL supplies LCD setup commands. These function pointers tell it how to
  // send. They are callbacks that LVGL calls later whenever commands or pixels
  // are ready.
  lv_display_t *display = lv_ili9341_create(
      LCD_H_RES, LCD_V_RES, LV_LCD_FLAG_NONE, lcd_send_cmd, lcd_send_color);

  if (display == NULL) {
    Error_Handler();
  }

  printf("LCD: display created\r\n");
  // Match the ILI9341's high-byte-first RGB565 format so rendering can write
  // the SPI byte order directly.
  lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565_SWAPPED);
  // Partial rendering sends strips into the LCD's own display RAM.
  // LVGL expects the capacity of ONE buffer here, not the total of both.
  lv_display_set_buffers(display, lcd_draw_buffer[0], lcd_draw_buffer[1],
                         sizeof(lcd_draw_buffer[0]),
                         LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_display_set_flush_wait_cb(display, lcd_flush_wait);
  lv_timer_set_period(lv_display_get_refr_timer(display),
                      LCD_REFRESH_PERIOD_MS);

  lv_indev_t *touch = lv_indev_create();
  if (touch == NULL) {
    Error_Handler();
  }
  lv_indev_set_type(touch, LV_INDEV_TYPE_POINTER);
  lv_indev_set_display(touch, display);
  lv_indev_set_read_cb(touch, touch_read);

  lv_timer_t *touch_timer = lv_indev_get_read_timer(touch);
  if (touch_timer == NULL) {
    printf("LCD: cannot create touch timer\r\n");
    Error_Handler();
  }
  lv_timer_set_period(touch_timer, LCD_TOUCH_PERIOD_MS);

  printf("Created LVGL display\r\n");
}
