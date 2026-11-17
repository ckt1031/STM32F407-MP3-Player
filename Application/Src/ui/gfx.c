#include "ui/gfx.h"

#include "ui/font8x16.h"
#include <stddef.h>

/* The driver consumes a byte stream, so explicitly place the high byte
 * first instead of relying on the Cortex-M memory representation. */
static void put_be16(uint8_t *destination, uint16_t value) {
  destination[0] = (uint8_t)(value >> 8);
  destination[1] = (uint8_t)value;
}

void gfx_fill(gfx_surface_t surface, uint16_t color) {
  size_t pixels = (size_t)surface.width * surface.height;
  for (size_t i = 0; i < pixels; ++i) {
    put_be16(&surface.pixels[i * 2U], color);
  }
}

void gfx_text(gfx_surface_t surface, int32_t x, const char *text,
              uint16_t color) {
  int32_t cursor_x = x;

  for (const char *character = text; *character != '\0'; ++character) {
    if (*character == '\n') {
      break;
    }
    /* A graphic LCD needs pixel patterns for text: unlike a character LCD,
     * sending an ASCII code alone does not draw a glyph. The font supplies
     * 16 rows, with bit 0 at the left edge of each eight-pixel row. */
    const uint8_t *glyph = ui_font8x16_glyph(*character);
    for (uint8_t row = 0U; row < UI_FONT8X16_HEIGHT; ++row) {
      uint8_t bits = glyph[row];
      for (uint8_t column = 0U; column < UI_FONT8X16_WIDTH; ++column) {
        if ((bits & (1U << column)) == 0U) {
          continue;
        }
        int32_t pixel_x = cursor_x + column;
        if (pixel_x >= 0 && pixel_x < surface.width) {
          size_t offset = ((size_t)row * surface.width + (size_t)pixel_x) * 2U;
          put_be16(&surface.pixels[offset], color);
        }
      }
    }
    cursor_x += UI_FONT8X16_WIDTH;
  }
}
