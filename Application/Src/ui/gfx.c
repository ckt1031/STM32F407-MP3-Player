#include "ui/gfx.h"

#include "ui/font8x16.h"
#include <stddef.h>

static void put_be16(uint8_t *destination, uint16_t value) {
  destination[0] = (uint8_t)(value >> 8);
  destination[1] = (uint8_t)value;
}

uint16_t gfx_rgb565(uint8_t red, uint8_t green, uint8_t blue) {
  return (uint16_t)(((uint16_t)red & 0xf8U) << 8) |
         (uint16_t)(((uint16_t)green & 0xfcU) << 3) |
         (uint16_t)((uint16_t)blue >> 3);
}

void gfx_fill(gfx_surface_t surface, uint16_t color) {
  size_t pixels = (size_t)surface.width * surface.height;
  for (size_t i = 0; i < pixels; ++i) {
    put_be16(&surface.pixels[i * 2U], color);
  }
}

void gfx_text(gfx_surface_t surface, int32_t x, int32_t y, const char *text,
              uint16_t color, uint8_t scale) {
  if (scale == 0U) {
    scale = 1U;
  }
  int32_t cursor_x = x;
  int32_t cursor_y = y;
  int32_t advance = (int32_t)UI_FONT8X16_WIDTH * scale;

  for (const char *character = text; *character != '\0'; ++character) {
    if (*character == '\n') {
      cursor_x = x;
      cursor_y += (int32_t)UI_FONT8X16_HEIGHT * scale;
      continue;
    }

    const uint8_t *glyph = ui_font8x16_glyph(*character);
    for (uint8_t row = 0U; row < UI_FONT8X16_HEIGHT; ++row) {
      uint8_t bits = glyph[row];
      for (uint8_t column = 0U; column < UI_FONT8X16_WIDTH; ++column) {
        if ((bits & (1U << column)) == 0U) {
          continue;
        }
        for (uint8_t dy = 0U; dy < scale; ++dy) {
          int32_t pixel_y = cursor_y + (int32_t)row * scale + dy;
          if (pixel_y < 0 || pixel_y >= surface.height) {
            continue;
          }
          for (uint8_t dx = 0U; dx < scale; ++dx) {
            int32_t pixel_x = cursor_x + (int32_t)column * scale + dx;
            if (pixel_x < 0 || pixel_x >= surface.width) {
              continue;
            }
            size_t offset =
                ((size_t)pixel_y * surface.width + (size_t)pixel_x) * 2U;
            put_be16(&surface.pixels[offset], color);
          }
        }
      }
    }
    cursor_x += advance;
  }
}
