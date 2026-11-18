#include "ui/page.h"

#include "display/ili9341.h"
#include "ui/draw.h"
#include "ui/theme.h"

static const ui_rect_t back_rect = {
    .x = 8U,
    .y = 8U,
    .width = 52U,
    .height = 44U,
};

void ui_page_draw_back(void) {
  ui_draw_button(back_rect, "BACK");
}

void ui_page_draw(const char *title) {
  ui_draw_fill(0U, 0U, ILI9341_WIDTH, ILI9341_HEIGHT, UI_THEME_BACKGROUND);
  ui_draw_fill(0U, 0U, ILI9341_WIDTH, UI_PAGE_HEADER_HEIGHT, UI_THEME_HEADER);
  ui_page_draw_back();
  ui_draw_text(68U, 20U, 124U, title, UI_THEME_ACCENT, UI_THEME_HEADER,
               UI_ALIGN_RIGHT);
}

bool ui_page_back_pressed(const ui_input_t *input) {
  return ui_input_hit(input, back_rect);
}
