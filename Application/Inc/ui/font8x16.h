#ifndef UI_FONT8X16_H
#define UI_FONT8X16_H

#include <stdint.h>

#define UI_FONT8X16_WIDTH 8U
#define UI_FONT8X16_HEIGHT 16U

/* Each glyph row uses bit 0 for the leftmost pixel. */
const uint8_t *ui_font8x16_glyph(char character);

#endif
