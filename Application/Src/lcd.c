#include "lcd.h"

#include "cmsis_os2.h"
#include "lvgl.h"
#include "main.h"
#include "stm32f4xx_hal.h"
#include <stdbool.h>
#include <stdio.h>

#define LCD_H_RES 240
#define LCD_V_RES 320
#define LCD_DRAW_LINES 10
#define BUS_SPI1_POLL_TIMEOUT 0x1000U
#define LCD_DMA_TIMEOUT_MS 1000U

// Double-buffered DMA-accessible SRAM.
// https://lvgl.io/docs/open/main-modules/display/setup#two-buffers
_Alignas(LV_DRAW_BUF_ALIGN) static uint8_t
    lcd_draw_buffer[2][LCD_H_RES * LCD_DRAW_LINES * 2];

// One transfer at a time; the ISR signals completion to the task.
static osSemaphoreId_t lcd_dma_done;
static bool lcd_dma_pending;
static volatile HAL_StatusTypeDef lcd_dma_status;
static lv_obj_t *connection_label;

// SPI handle for the LCD.
// This is used to send commands and pixel data to the display.
extern SPI_HandleTypeDef hspi1;

// Round milliseconds up to RTOS ticks.
// https://arm-software.github.io/CMSIS_6/latest/RTOS2/group__CMSIS__RTOS__Wait.html
static uint32_t lcd_ms_to_ticks(uint32_t ms) {
  return (uint32_t)(((uint64_t)ms * osKernelGetTickFreq() + 999U) / 1000U);
}

static void lcd_delay_ms(uint32_t ms) {
  if (ms > 0) {
    osDelay(lcd_ms_to_ticks(ms));
  }
}

// Block until DMA completes before reusing the SPI bus.
static void lcd_wait_transfer(void) {
  if (!lcd_dma_pending) {
    return;
  }

  osStatus_t status =
      osSemaphoreAcquire(lcd_dma_done, lcd_ms_to_ticks(LCD_DMA_TIMEOUT_MS));
  lcd_dma_pending = false;
  if (status != osOK || lcd_dma_status != HAL_OK) {
    HAL_StatusTypeDef abort_status = HAL_SPI_Abort(&hspi1);
    HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET);
    printf("LCD DMA failed: wait=%d, transfer=%d, abort=%d\r\n", (int)status,
           (int)lcd_dma_status, (int)abort_status);
    Error_Handler();
  }
}

// LVGL clears flushing when this semaphore wait returns.
// https://lvgl.io/docs/open/main-modules/display/setup#flush-wait-callback
static void lcd_flush_wait(lv_display_t *disp) {
  (void)disp;
  lcd_wait_transfer();
}

// ISR-safe semaphore release; IRQ priority must be >= 5 here.
// https://arm-software.github.io/CMSIS_6/latest/RTOS2/group__CMSIS__RTOS__SemaphoreMgmt.html
static void lcd_dma_complete(HAL_StatusTypeDef status) {
  HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET);
  lcd_dma_status = status;
  if (osSemaphoreRelease(lcd_dma_done) != osOK) {
    lcd_dma_status = HAL_ERROR;
  }
}

// HAL waits for SPI completion before this callback (SPI_DMATransmitCplt).
// https://github.com/STMicroelectronics/stm32f4xx-hal-driver/blob/master/Src/stm32f4xx_hal_spi.c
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

// HAL uses a uint16_t byte count in 8-bit SPI mode.
static HAL_StatusTypeDef lcd_spi_write(const uint8_t *data, size_t size) {
  while (size > 0) {
    uint16_t count = size > UINT16_MAX ? UINT16_MAX : (uint16_t)size;
    HAL_StatusTypeDef status =
        HAL_SPI_Transmit(&hspi1, data, count, BUS_SPI1_POLL_TIMEOUT);
    if (status != HAL_OK) {
      return status;
    }
    // HAL's 8-bit transmit loop advances one byte per transfer count.
    // https://github.com/STMicroelectronics/stm32f4xx-hal-driver/blob/master/Src/stm32f4xx_hal_spi.c
    // https://github.com/STMicroelectronics/stm32f4xx-hal-driver/blob/master/Src/stm32f4xx_hal_spi.c#L799
    data += count;
    size -= count;
  }
  return HAL_OK;
}

// Commands are synchronous; pixels use DMA.
// https://lvgl.io/docs/open/integration/external_display_controllers/gen_mipi#usage
static void lcd_send_cmd(lv_display_t *disp, const uint8_t *cmd,
                         size_t cmd_size, const uint8_t *param,
                         size_t param_size) {
  (void)disp;
  lcd_wait_transfer();
  /* DCX low (command) */
  HAL_GPIO_WritePin(LCD_DCX_GPIO_Port, LCD_DCX_Pin, GPIO_PIN_RESET);
  /* CS low */
  HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_RESET);
  /* send command */
  HAL_StatusTypeDef status = lcd_spi_write(cmd, cmd_size);
  if (status == HAL_OK && param_size > 0) {
    /* DCX high (data) */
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

// CS stays low until DMA completion.
static void lcd_send_color(lv_display_t *disp, const uint8_t *cmd,
                           size_t cmd_size, uint8_t *param, size_t param_size) {
  (void)disp;
  lcd_wait_transfer();
  if (param_size == 0 || param_size > UINT16_MAX) {
    Error_Handler();
    return;
  }
  /* ILI9341 expects the high byte first; STM32 stores RGB565 little-endian. */
  lv_draw_rgb565_swap(param, param_size / 2);
  HAL_GPIO_WritePin(LCD_DCX_GPIO_Port, LCD_DCX_Pin, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_RESET);
  HAL_StatusTypeDef status = lcd_spi_write(cmd, cmd_size);
  if (status == HAL_OK) {
    HAL_GPIO_WritePin(LCD_DCX_GPIO_Port, LCD_DCX_Pin, GPIO_PIN_SET);
    lcd_dma_status = HAL_OK;
    // Set before starting DMA: completion may arrive immediately.
    lcd_dma_pending = true;
    status = HAL_SPI_Transmit_DMA(&hspi1, param, (uint16_t)param_size);
  }
  if (status != HAL_OK) {
    lcd_dma_pending = false;
    HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET);
    printf("LCD DMA start failed: %d\r\n", (int)status);
    Error_Handler();
  }
}

// Initialize in task context; CubeMX must configure SPI1 TX DMA.
void lcd_lvgl_init(void) {
  if (hspi1.hdmatx == NULL) {
    printf("LCD requires SPI1_TX DMA configuration in CubeMX\r\n");
    Error_Handler();
    return;
  }
  /* Start empty: only the completion/error IRQ supplies a token. */
  lcd_dma_done = osSemaphoreNew(1, 0, NULL);
  if (lcd_dma_done == NULL) {
    Error_Handler();
    return;
  }
  // Initialize the LCD display
  lv_init();
  printf("Initialized LVGL\r\n");
  // LVGL ticks are milliseconds; delays yield to FreeRTOS.
  // https://lvgl.io/docs/open/integration/overview#tick-interface
  lv_tick_set_cb(HAL_GetTick);
  lv_delay_set_cb(lcd_delay_ms);

  // Pulse active-low reset with CS inactive.
  HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET);
  HAL_GPIO_WritePin(LCD_DCX_GPIO_Port, LCD_DCX_Pin, GPIO_PIN_SET);
  HAL_GPIO_WritePin(LCD_RESET_GPIO_Port, LCD_RESET_Pin, GPIO_PIN_RESET);
  lcd_delay_ms(100);
  HAL_GPIO_WritePin(LCD_RESET_GPIO_Port, LCD_RESET_Pin, GPIO_PIN_SET);
  lcd_delay_ms(100);

  HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET);
  HAL_GPIO_WritePin(LCD_DCX_GPIO_Port, LCD_DCX_Pin, GPIO_PIN_SET);

  printf("Initialized LCD display pins\r\n");

  // Setup the display:
  // https://lvgl.io/docs/open/integration/external_display_controllers/ili9341

  lv_display_t *display = lv_ili9341_create(
      LCD_H_RES, LCD_V_RES, LV_LCD_FLAG_NONE, lcd_send_cmd, lcd_send_color);

  if (display == NULL) {
    Error_Handler();
  }

  lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
  /* buf_size is per buffer, not the combined size of both array elements. */
  lv_display_set_buffers(display, lcd_draw_buffer[0], lcd_draw_buffer[1],
                         sizeof(lcd_draw_buffer[0]),
                         LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_display_set_flush_wait_cb(display, lcd_flush_wait);

  lv_obj_t *title_label = lv_label_create(lv_scr_act());
  lv_label_set_text(title_label, "Cool Music Player");
  lv_obj_set_pos(title_label, 8, 8);

  connection_label = lv_label_create(lv_scr_act());
  lv_label_set_text(connection_label, "ESP32-C6 Connection: FAILED");
  lv_obj_set_pos(connection_label, 8, 32);

  printf("Created LVGL display\r\n");
}

void lcd_set_esp_connection_status(bool connected) {
  if (connection_label != NULL) {
    lv_label_set_text(connection_label, connected
                                            ? "ESP32-C6 Connection: OK"
                                            : "ESP32-C6 Connection: FAILED");
  }
}

// https://lvgl.io/docs/open/integration/overview#operating-systems-and-threads
void lcd_lvgl_loop(void) {
  /* Periodically call the LVGL timer handler */
  uint32_t time_till_next = lv_timer_handler();

  // Yield briefly for zero or LVGL's no-timer sentinel.
  if (time_till_next == LV_NO_TIMER_READY || time_till_next == 0) {
    time_till_next = 5;
  }
  lcd_delay_ms(time_till_next);
}
