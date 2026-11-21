#include "ui/font8x16.h"
#include "ui/gfx.h"

#include "unity.h"
#include <stdbool.h>
#include <stdint.h>

void setUp(void) {}
void tearDown(void) {}

static void test_text_clips_on_both_sides_and_keeps_rgb565_byte_order(void) {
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
      TEST_ASSERT_EQUAL_HEX8(set ? 0xabU : 0x12U, pixels[offset]);
      TEST_ASSERT_EQUAL_HEX8(set ? 0xcdU : 0x34U, pixels[offset + 1U]);
    }
  }
}

static void test_empty_text_and_unsupported_character(void) {
  uint8_t pixels[8U * UI_FONT8X16_HEIGHT * 2U];
  uint8_t expected[sizeof(pixels)];
  gfx_surface_t surface = {pixels, 8U, UI_FONT8X16_HEIGHT};
  gfx_surface_t reference = {expected, 8U, UI_FONT8X16_HEIGHT};
  const char unsupported[] = {(char)0xff, '\0'};
  gfx_fill(surface, 0x1234U);
  gfx_fill(reference, 0x1234U);
  gfx_text(surface, 0, "", 0xabcdU);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, pixels, sizeof(pixels));

  gfx_text(surface, 0, unsupported, 0xabcdU);
  gfx_text(reference, 0, "?", 0xabcdU);
  TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, pixels, sizeof(pixels));
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_text_clips_on_both_sides_and_keeps_rgb565_byte_order);
  RUN_TEST(test_empty_text_and_unsupported_character);
  return UNITY_END();
}
