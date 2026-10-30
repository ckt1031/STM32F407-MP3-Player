#include "lcd.h"

#include "cmsis_os2.h"
#include "lvgl.h"
#include "main.h"
#include "stm32f4xx_hal.h"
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

/* RGB565 = 5 red + 6 green + 5 blue bits: 2 bytes per pixel.
 * Two 10-row strips use 9,600 bytes. A full frame would need 153,600.
 * LVGL draws into one while DMA reads the other. Keep both in SRAM, not CCM:
 * the F407's DMA cannot access CCM. SPI DMA uses normal mode, not hardware A/B.
 */
_Alignas(LV_DRAW_BUF_ALIGN) static uint8_t
    lcd_draw_buffer[2][LCD_H_RES * LCD_DRAW_LINES * 2];

// The UI task tracks whether a transfer still needs to be waited for.
// The semaphore holds one completion notification from the IRQ until consumed.
// volatile makes status reloadable after IRQ writes. The semaphore handles
// waiting.
static osSemaphoreId_t lcd_dma_done;
static bool lcd_dma_pending;
static volatile HAL_StatusTypeDef lcd_dma_status;

// CubeMX configures SPI1 and its TX DMA. This module owns LCD transactions.
extern SPI_HandleTypeDef hspi1;

// osDelay takes scheduler ticks, not milliseconds. Round up to avoid zero
// ticks.
static uint32_t lcd_ms_to_ticks(uint32_t ms) {
  return (uint32_t)(((uint64_t)ms * osKernelGetTickFreq() + 999U) / 1000U);
}

static void lcd_delay_ms(uint32_t ms) {
  if (ms > 0) {
    // Block this task so FreeRTOS can run other work during the delay.
    osDelay(lcd_ms_to_ticks(ms));
  }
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
  if (status != osOK || lcd_dma_status != HAL_OK) {
    // Stop the transfer before deselecting the LCD. Recovery is fatal here.
    HAL_StatusTypeDef abort_status = HAL_SPI_Abort(&hspi1);
    HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET);
    printf("LCD DMA failed: wait=%d, transfer=%d, abort=%d\r\n", (int)status,
           (int)lcd_dma_status, (int)abort_status);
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
  // Red 0xF800 is stored as 00 F8 on STM32. The LCD needs F8 00.
  // Swap bytes within each pixel, not the RGB fields or SPI's MSB-first bit
  // order. param_size counts bytes. The swap function counts 2-byte pixels.
  lv_draw_rgb565_swap(param, param_size / 2);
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
void lcd_lvgl_init(void) {
  if (hspi1.hdmatx == NULL) {
    printf("LCD requires SPI1_TX DMA configuration in CubeMX\r\n");
    Error_Handler();
    return;
  }
  // Capacity 1, initial count 0. Release adds a notification, acquire consumes
  // it. If the IRQ finishes before we wait, its notification is kept here.
  lcd_dma_done = osSemaphoreNew(1, 0, NULL);
  if (lcd_dma_done == NULL) {
    Error_Handler();
    return;
  }
  lv_init();
  printf("Initialized LVGL\r\n");
  // LVGL needs elapsed milliseconds for timers. Waiting uses the RTOS
  // separately.
  lv_tick_set_cb(HAL_GetTick);
  lv_delay_set_cb(lcd_delay_ms);

  // Hold active-low reset, then allow startup time before sending commands.
  HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET);
  HAL_GPIO_WritePin(LCD_DCX_GPIO_Port, LCD_DCX_Pin, GPIO_PIN_SET);
  HAL_GPIO_WritePin(LCD_RESET_GPIO_Port, LCD_RESET_Pin, GPIO_PIN_RESET);
  lcd_delay_ms(100);
  HAL_GPIO_WritePin(LCD_RESET_GPIO_Port, LCD_RESET_Pin, GPIO_PIN_SET);
  lcd_delay_ms(100);

  HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET);
  HAL_GPIO_WritePin(LCD_DCX_GPIO_Port, LCD_DCX_Pin, GPIO_PIN_SET);

  printf("Initialized LCD display pins\r\n");

  // LVGL supplies LCD setup commands. These function pointers tell it how to
  // send. They are callbacks that LVGL calls later whenever commands or pixels
  // are ready.
  lv_display_t *display = lv_ili9341_create(
      LCD_H_RES, LCD_V_RES, LV_LCD_FLAG_NONE, lcd_send_cmd, lcd_send_color);

  if (display == NULL) {
    Error_Handler();
  }

  lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
  // Partial rendering sends strips into the LCD's own display RAM.
  // LVGL expects the capacity of ONE buffer here, not the total of both.
  lv_display_set_buffers(display, lcd_draw_buffer[0], lcd_draw_buffer[1],
                         sizeof(lcd_draw_buffer[0]),
                         LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_display_set_flush_wait_cb(display, lcd_flush_wait);

  // A label becomes font pixels in the draw buffers, not character codes on
  // SPI.
  lv_obj_t *title_label = lv_label_create(lv_scr_act());
  lv_label_set_text(title_label, "Cool Music Player");
  lv_obj_set_pos(title_label, 8, 8);

  printf("Created LVGL display\r\n");
}

// Keep all LVGL work in the UI task. The IRQ never creates or updates widgets.
void lcd_lvgl_loop(void) {
  // Process drawing/timers, then sleep until LVGL next needs attention.
  uint32_t time_till_next = lv_timer_handler();

  // Zero would spin without yielding. The no-timer sentinel is not a delay.
  if (time_till_next == LV_NO_TIMER_READY || time_till_next == 0) {
    time_till_next = 5;
  }
  lcd_delay_ms(time_till_next);
}
