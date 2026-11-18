#ifndef TEST_UI_DRAW_H
#define TEST_UI_DRAW_H

#include "ui/screen.h"
#include <stdint.h>

typedef enum {
  UI_ALIGN_LEFT,
  UI_ALIGN_CENTER,
  UI_ALIGN_RIGHT,
} ui_align_t;

void ui_draw_fill(uint16_t x, uint16_t y, uint16_t width, uint16_t height,
                  uint16_t color);
void ui_draw_border(uint16_t x, uint16_t y, uint16_t width, uint16_t height,
                    uint16_t thickness, uint16_t color);
void ui_draw_text(uint16_t x, uint16_t y, uint16_t width, const char *text,
                  uint16_t foreground, uint16_t background,
                  ui_align_t alignment);
void ui_draw_button(ui_rect_t rect, const char *label);

#endif
