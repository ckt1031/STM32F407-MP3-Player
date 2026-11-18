#ifndef UI_DRAW_H
#define UI_DRAW_H

#include "stm32f4xx_hal.h"
#include "ui/screen.h"
#include <stdbool.h>
#include <stdint.h>

/* Drawing coordinates are display pixels with the origin at the top left.
 * These helpers run in the UI task and stop in Error_Handler on LCD errors. */
typedef enum {
  UI_ALIGN_LEFT,
  UI_ALIGN_CENTER,
  UI_ALIGN_RIGHT,
} ui_align_t;

void ui_draw_fill(uint16_t x, uint16_t y, uint16_t width, uint16_t height,
                  uint16_t color);
/* Border lies inside the rectangle; if too thick, the rectangle is filled. */
void ui_draw_border(uint16_t x, uint16_t y, uint16_t width, uint16_t height,
                    uint16_t thickness, uint16_t color);
/* Draw one 16-pixel-high line in the given width, painting its background.
 * Alignment is within that width; text that does not fit is clipped. The
 * rectangle must fit on the display and text must be NUL-terminated. */
void ui_draw_text(uint16_t x, uint16_t y, uint16_t width, const char *text,
                  uint16_t foreground, uint16_t background,
                  ui_align_t alignment);

/* Draw a button with a centered one-line label. */
void ui_draw_button(ui_rect_t rect, const char *label);

#endif
