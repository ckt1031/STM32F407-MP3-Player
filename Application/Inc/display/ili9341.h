#ifndef DISPLAY_ILI9341_H
#define DISPLAY_ILI9341_H

#include "stm32f4xx_hal.h"
#include <stddef.h>
#include <stdint.h>

#define ILI9341_WIDTH 240U
#define ILI9341_HEIGHT 320U

#define ILI9341_RGB565(r, g, b)                                               \
  ((uint16_t)((((uint16_t)(r) & 0xf8U) << 8) |                                \
              (((uint16_t)(g) & 0xfcU) << 3) | ((uint16_t)(b) >> 3)))

HAL_StatusTypeDef ili9341_init(void);
HAL_StatusTypeDef ili9341_fill_rect(uint16_t x, uint16_t y, uint16_t width,
                                    uint16_t height, uint16_t color);
HAL_StatusTypeDef ili9341_write_rgb565(uint16_t x, uint16_t y, uint16_t width,
                                       uint16_t height, const uint8_t *pixels,
                                       size_t size);

#endif
