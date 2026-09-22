#include "lcd.h"

#include "main.h"
#include "lvgl.h"

#define LCD_WIDTH 240
#define LCD_HEIGHT 320
#define LCD_BUFFER_LINES 20

/* SPI1: PA5=SCK, PA7=MOSI; PB0=CS, PB1=DC, PB10=RESET. */
#define LCD_CS_PIN GPIO_PIN_0
#define LCD_DC_PIN GPIO_PIN_1
#define LCD_RESET_PIN GPIO_PIN_10
#define LCD_GPIO_PORT GPIOB

extern SPI_HandleTypeDef hspi1;

/* Partial rendering keeps the buffer to 20 rows instead of a full frame. */
static uint8_t draw_buffer[LCD_WIDTH * LCD_BUFFER_LINES * 2];

/* DC low selects a command; DC high selects its optional data bytes. */
static void send_command(lv_display_t *display, const uint8_t *command,
                         size_t command_size, const uint8_t *parameters,
                         size_t parameter_size) {
  (void)display;

  HAL_GPIO_WritePin(LCD_GPIO_PORT, LCD_CS_PIN, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(LCD_GPIO_PORT, LCD_DC_PIN, GPIO_PIN_RESET);
  if (HAL_SPI_Transmit(&hspi1, (uint8_t *)command, command_size,
                       HAL_MAX_DELAY) != HAL_OK) {
    Error_Handler();
  }

  if (parameter_size != 0) {
    HAL_GPIO_WritePin(LCD_GPIO_PORT, LCD_DC_PIN, GPIO_PIN_SET);
    if (HAL_SPI_Transmit(&hspi1, (uint8_t *)parameters, parameter_size,
                         HAL_MAX_DELAY) != HAL_OK) {
      Error_Handler();
    }
  }
  HAL_GPIO_WritePin(LCD_GPIO_PORT, LCD_CS_PIN, GPIO_PIN_SET);
}

/* A blocking transfer lets us release LVGL's buffer as soon as SPI returns. */
static void send_color(lv_display_t *display, const uint8_t *command,
                       size_t command_size, uint8_t *pixels, size_t pixel_size) {
  HAL_GPIO_WritePin(LCD_GPIO_PORT, LCD_CS_PIN, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(LCD_GPIO_PORT, LCD_DC_PIN, GPIO_PIN_RESET);
  if (HAL_SPI_Transmit(&hspi1, (uint8_t *)command, command_size,
                       HAL_MAX_DELAY) != HAL_OK) {
    Error_Handler();
  }

  HAL_GPIO_WritePin(LCD_GPIO_PORT, LCD_DC_PIN, GPIO_PIN_SET);
  if (HAL_SPI_Transmit(&hspi1, pixels, pixel_size, HAL_MAX_DELAY) != HAL_OK) {
    Error_Handler();
  }
  HAL_GPIO_WritePin(LCD_GPIO_PORT, LCD_CS_PIN, GPIO_PIN_SET);
  lv_display_flush_ready(display);
}

void lcd_init(void) {
  /* Hold reset low, then allow the controller to start before sending commands. */
  HAL_GPIO_WritePin(LCD_GPIO_PORT, LCD_CS_PIN, GPIO_PIN_SET);
  HAL_GPIO_WritePin(LCD_GPIO_PORT, LCD_RESET_PIN, GPIO_PIN_RESET);
  HAL_Delay(20);
  HAL_GPIO_WritePin(LCD_GPIO_PORT, LCD_RESET_PIN, GPIO_PIN_SET);
  HAL_Delay(120);

  lv_display_t *display = lv_ili9341_create(
      LCD_WIDTH, LCD_HEIGHT, LV_LCD_FLAG_NONE, send_command, send_color);
  if (display == NULL) {
    Error_Handler();
  }
  /* SPI sends the RGB565 high byte first; LVGL renders in that wire order. */
  lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565_SWAPPED);
  lv_display_set_buffers(display, draw_buffer, NULL, sizeof(draw_buffer),
                         LV_DISPLAY_RENDER_MODE_PARTIAL);
}
