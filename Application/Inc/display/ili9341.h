#ifndef DISPLAY_ILI9341_H
#define DISPLAY_ILI9341_H

#include "stm32f4xx_hal.h"
#include <stddef.h>
#include <stdint.h>

/* Portrait coordinates: (0, 0) is the top left; x increases right and
 * y increases down. Width and height are measured in pixels. */
#define ILI9341_WIDTH 240U
#define ILI9341_HEIGHT 320U

/* Keep the most significant 5 red, 6 green, and 5 blue bits from
 * 8-bit channels. The resulting word is RRRRRGGGGGGBBBBB; converting
 * back cannot recover the discarded low bits (see the LCD lecture). */
#define ILI9341_RGB565(r, g, b)                                               \
  ((uint16_t)((((uint16_t)(r) & 0xf8U) << 8) |                                \
              (((uint16_t)(g) & 0xfcU) << 3) | ((uint16_t)(b) >> 3)))

/* The UI task owns the LCD and SPI1. Initialize once from that task after
 * SPI1 and the RTOS are ready; these operations wait for their transfers. */
HAL_StatusTypeDef ili9341_init(void);
/* Rectangles must be nonempty and entirely inside the display. */
HAL_StatusTypeDef ili9341_fill_rect(uint16_t x, uint16_t y, uint16_t width,
                                    uint16_t height, uint16_t color);
/* pixels contains exactly width * height * 2 bytes, in row-major order,
 * with each RGB565 pixel high byte first. Keep it valid and unchanged until
 * this blocking call returns. Invalid rectangles or sizes return HAL_ERROR. */
HAL_StatusTypeDef ili9341_write_rgb565(uint16_t x, uint16_t y, uint16_t width,
                                       uint16_t height, const uint8_t *pixels,
                                       size_t size);

#endif
