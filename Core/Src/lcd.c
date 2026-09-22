#include "lcd.h"

#include "lvgl.h"
#include "main.h"

#define LCD_WIDTH 240
#define LCD_HEIGHT 320
#define LCD_BUFFER_LINES 20

/* SPI1: PA5=SCK, PA7=MOSI; PB0=CS, PB1=DC, PB10=RESET. */
#define LCD_CS_PIN GPIO_PIN_0
#define LCD_DC_PIN GPIO_PIN_1
#define LCD_RESET_PIN GPIO_PIN_10
#define LCD_GPIO_PORT GPIOB

extern SPI_HandleTypeDef hspi1;

/* The porting guide uses a small buffer with PARTIAL rendering; 20 RGB565
 * rows use 9.6 KB instead of a full 153.6 KB frame.
 * https://lvgl.io/docs/open/getting_started/porting */
static uint8_t draw_buffer[LCD_WIDTH * LCD_BUFFER_LINES * 2];

/* LVGL's ILI9341 driver provides controller commands; this callback sends
 * them over STM32 SPI. DC low selects a command, high selects its data.
 * https://lvgl.io/docs/open/integration/external_display_controllers/ili9341 */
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

/* The built-in driver owns the flush callback. This blocking SPI transfer
 * releases LVGL's draw buffer only after all pixels have been sent.
 * https://lvgl.io/docs/open/integration/external_display_controllers/gen_mipi
 */
static void send_color(lv_display_t *display, const uint8_t *command,
                       size_t command_size, uint8_t *pixels,
                       size_t pixel_size) {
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
  /* Hold reset low, then allow the controller to start before sending commands.
   */
  HAL_GPIO_WritePin(LCD_GPIO_PORT, LCD_CS_PIN, GPIO_PIN_SET);
  HAL_GPIO_WritePin(LCD_GPIO_PORT, LCD_RESET_PIN, GPIO_PIN_RESET);
  HAL_Delay(20);
  HAL_GPIO_WritePin(LCD_GPIO_PORT, LCD_RESET_PIN, GPIO_PIN_SET);
  HAL_Delay(120);

  /* Creates the LVGL display and installs the ILI9341 flush callback.
   * Only the command and pixel SPI callbacks are platform-specific. */
  lv_display_t *display = lv_ili9341_create(
      LCD_WIDTH, LCD_HEIGHT, LV_LCD_FLAG_NONE, send_command, send_color);
  if (display == NULL) {
    Error_Handler();
  }
  /* RGB565_SWAPPED renders the SPI byte order directly, without a swap loop.
   * https://lvgl.io/docs/open/main-modules/display/color_format */
  lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565_SWAPPED);
  lv_display_set_buffers(display, draw_buffer, NULL, sizeof(draw_buffer),
                         LV_DISPLAY_RENDER_MODE_PARTIAL);
}
