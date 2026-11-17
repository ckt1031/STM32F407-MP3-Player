#ifndef TEST_ILI9341_H
#define TEST_ILI9341_H

#define ILI9341_WIDTH 240U
#define ILI9341_HEIGHT 320U

#define ILI9341_RGB565(r, g, b)                                               \
  ((uint16_t)((((uint16_t)(r) & 0xf8U) << 8) |                                \
              (((uint16_t)(g) & 0xfcU) << 3) | ((uint16_t)(b) >> 3)))

#endif
