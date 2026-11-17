#include "ui/font8x16.h"
#include "ui/gfx.h"

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>

int main(void) {
  uint8_t pixels[8U * UI_FONT8X16_HEIGHT * 2U];
  gfx_surface_t surface = {pixels, 8U, UI_FONT8X16_HEIGHT};
  gfx_fill(surface, 0x1234U);
  gfx_text(surface, -4, "AB", 0xabcdU);
  const uint8_t *a = ui_font8x16_glyph('A');
  const uint8_t *b = ui_font8x16_glyph('B');
  for (unsigned y = 0; y < UI_FONT8X16_HEIGHT; ++y) {
    for (unsigned x = 0; x < 8U; ++x) {
      bool set = x < 4U ? (a[y] & (1U << (x + 4U))) != 0U
                        : (b[y] & (1U << (x - 4U))) != 0U;
      unsigned offset = (y * 8U + x) * 2U;
      assert(pixels[offset] == (set ? 0xabU : 0x12U));
      assert(pixels[offset + 1U] == (set ? 0xcdU : 0x34U));
    }
  }
  return 0;
}
