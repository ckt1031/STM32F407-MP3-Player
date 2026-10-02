#include "lcd.h"

#include "cmsis_os2.h"
#include "lvgl.h"
#include "main.h"
#include "stm32f4xx_hal.h"
#include <stdio.h>

#define LCD_H_RES 240
#define LCD_V_RES 320
#define LCD_DRAW_LINES 20
#define BUS_SPI1_POLL_TIMEOUT 0x1000U

_Alignas(LV_DRAW_BUF_ALIGN) static uint8_t
    lcd_draw_buffer[LCD_H_RES * LCD_DRAW_LINES * 2];

// SPI handle for the LCD.
// This is used to send commands and pixel data to the display.
extern SPI_HandleTypeDef hspi1;

/* HAL counts bytes with the configured 8-bit SPI data size. */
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

/* Keep CS asserted across the command and its optional data. */
static void lcd_send_cmd(lv_display_t *disp, const uint8_t *cmd, size_t cmd_size,
                         const uint8_t *param, size_t param_size) {
  (void)disp;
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
    printf("LCD SPI transfer failed: %d\n", (int)status);
    Error_Handler();
  }
}

/* SPI1 has no TX DMA configured; complete each pixel transfer synchronously. */
static void lcd_send_color(lv_display_t *disp, const uint8_t *cmd, size_t cmd_size,
                           uint8_t *param, size_t param_size) {
  /* ILI9341 expects the high byte first; STM32 stores RGB565 little-endian. */
  lv_draw_rgb565_swap(param, param_size / 2);
  lcd_send_cmd(disp, cmd, cmd_size, param, param_size);
  lv_display_flush_ready(disp);
}

// Run once at the start of the application task.
void lcd_lvgl_init(void) {
  // Initialize the LCD display
  lv_init();
  printf("Initialized LVGL (version: %s)\n", lv_version_info());
  // Set the tick callback function for LVGL
  // https://lvgl.io/docs/open/integration/chip_vendors/stm32/add_lvgl_to_your_stm32_project
  // https://lvgl.io/docs/open/integration/overview#tick-interface
  lv_tick_set_cb(osKernelGetTickCount);

  /* Reset LCD
   * https://lvgl.io/docs/open/9.2/integration/driver/display/lcd_stm32_guide
   */
  HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET);
  HAL_GPIO_WritePin(LCD_DCX_GPIO_Port, LCD_DCX_Pin, GPIO_PIN_SET);
  HAL_GPIO_WritePin(LCD_RESET_GPIO_Port, LCD_RESET_Pin, GPIO_PIN_RESET);
  osDelay(100);
  HAL_GPIO_WritePin(LCD_RESET_GPIO_Port, LCD_RESET_Pin, GPIO_PIN_SET);
  osDelay(100);

  HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET);
  HAL_GPIO_WritePin(LCD_DCX_GPIO_Port, LCD_DCX_Pin, GPIO_PIN_SET);

  printf("Initialized LCD display pins\n");

  // Setup the display:
  // https://lvgl.io/docs/open/integration/external_display_controllers/ili9341

  /* Creates the LVGL display and installs the ILI9341 flush callback.
   * Only the command and pixel SPI callbacks are platform-specific. */
  lv_display_t *display = lv_ili9341_create(
      LCD_H_RES, LCD_V_RES, LV_LCD_FLAG_NONE, lcd_send_cmd, lcd_send_color);

  if (display == NULL) {
    Error_Handler();
  }

  lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
  lv_display_set_buffers(display, lcd_draw_buffer, NULL,
                         sizeof(lcd_draw_buffer), LV_DISPLAY_RENDER_MODE_PARTIAL);

  // Add testing word
  // https://lvgl.io/docs/open/widgets/label
  lv_obj_t *label = lv_label_create(lv_scr_act());
  lv_label_set_text(label, "Hello, LVGL!");

  printf("Created LVGL display\n");
}

// Run in LCD task loop (FreeRTOS task)
void lcd_lvgl_loop(void) {
  /* Periodically call the LVGL timer handler */
  uint32_t time_till_next = lv_timer_handler();

  /* Dynamic sleep based on LVGL's internal requirements */
  osDelay(time_till_next == 0 ? 5 : time_till_next);
}
