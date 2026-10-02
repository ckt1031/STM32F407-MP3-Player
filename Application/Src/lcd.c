#include "lcd.h"

#include "cmsis_os2.h"
#include "lvgl.h"
#include "main.h"
#include "stm32f4xx_hal.h"
#include <stdio.h>

#define LCD_H_RES 240
#define LCD_V_RES 320
#define BUS_SPI1_POLL_TIMEOUT 0x1000U

// SPI handle for the LCD.
// This is used to send commands and pixel data to the display.
extern SPI_HandleTypeDef hspi1;

/* Send short command to the LCD. This function shall wait until the transaction
 * finishes. */
void lcd_send_cmd(lv_display_t *disp, const uint8_t *cmd, size_t cmd_size,
                  const uint8_t *param, size_t param_size) {
  /* DCX low (command) */
  HAL_GPIO_WritePin(LCD_DCX_GPIO_Port, LCD_DCX_Pin, GPIO_PIN_RESET);
  /* CS low */
  HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_RESET);
  /* send command */
  if (HAL_SPI_Transmit(&hspi1, cmd, cmd_size, BUS_SPI1_POLL_TIMEOUT) ==
      HAL_OK) {
    /* DCX high (data) */
    HAL_GPIO_WritePin(LCD_DCX_GPIO_Port, LCD_DCX_Pin, GPIO_PIN_SET);
    /* for short data blocks we use polling transfer */
    HAL_SPI_Transmit(&hspi1, (uint8_t *)param, (uint16_t)param_size,
                     BUS_SPI1_POLL_TIMEOUT);
    /* CS high */
    HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET);
  }
}

/* Send large array of pixel data to the LCD. If necessary, this function has to
 * do the byte-swapping. This function can do the transfer in the background. */
void lcd_send_color(lv_display_t *disp, const uint8_t *cmd, size_t cmd_size,
                    uint8_t *param, size_t param_size) {
  /* DCX low (command) */
  HAL_GPIO_WritePin(LCD_DCX_GPIO_Port, LCD_DCX_Pin, GPIO_PIN_RESET);
  /* CS low */
  HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_RESET);
  /* send command */
  if (HAL_SPI_Transmit(&hspi1, cmd, cmd_size, BUS_SPI1_POLL_TIMEOUT) ==
      HAL_OK) {
    /* DCX high (data) */
    HAL_GPIO_WritePin(LCD_DCX_GPIO_Port, LCD_DCX_Pin, GPIO_PIN_SET);
    /* for color data use DMA transfer */
    /* Set the SPI in 16-bit mode to match endianness */
    // hspi1.Init.DataSize = SPI_DATASIZE_16BIT;
    // HAL_SPI_Init(&hspi1);
    // lcd_bus_busy = 1;
    HAL_SPI_Transmit_DMA(&hspi1, param, (uint16_t)param_size / 2);
    /* NOTE: CS will be reset in the transfer ready callback */
  }
}

// Run in global main initialization function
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
  HAL_GPIO_WritePin(LCD_RESET_GPIO_Port, LCD_RESET_Pin, GPIO_PIN_RESET);
  HAL_Delay(100); // lcd_lvgl_init DOES NOT run in FreeRTOS task
  HAL_GPIO_WritePin(LCD_RESET_GPIO_Port, LCD_RESET_Pin, GPIO_PIN_SET);
  HAL_Delay(100); // lcd_lvgl_init DOES NOT run in FreeRTOS task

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

  printf("Created LVGL display\n");
}

// Run in LCD task loop (FreeRTOS task)
void lcd_lvgl_loop(void) {
  /* Periodically call the LVGL timer handler */
  uint32_t time_till_next = lv_timer_handler();

  /* Dynamic sleep based on LVGL's internal requirements */
  osDelay(time_till_next == 0 ? 5 : time_till_next);
}
