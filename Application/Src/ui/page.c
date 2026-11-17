#include "ui/page.h"

#include "display/ili9341.h"
#include "ui/draw.h"
#include "ui/theme.h"

static const ui_rect_t back_rect = {
    .x = UI_PAGE_BACK_X,
    .y = UI_PAGE_BACK_Y,
    .width = UI_PAGE_BACK_WIDTH,
    .height = UI_PAGE_BACK_HEIGHT,
};

/* Shared page chrome: clear the display, draw a header and BACK button,
 * then put the title in the remaining header area. Individual screens draw
 * their content after calling this helper. */
void ui_page_draw(const char *title) {
  ui_draw_fill(0U, 0U, ILI9341_WIDTH, ILI9341_HEIGHT, UI_THEME_BACKGROUND);
  ui_draw_fill(0U, 0U, ILI9341_WIDTH, UI_PAGE_HEADER_HEIGHT, UI_THEME_HEADER);
  ui_draw_fill(back_rect.x, back_rect.y, back_rect.width, back_rect.height,
               UI_THEME_PANEL);
  ui_draw_border(back_rect.x, back_rect.y, back_rect.width, back_rect.height,
                 2U, UI_THEME_BORDER);
  ui_draw_text(back_rect.x, (uint16_t)(back_rect.y + 14U), back_rect.width,
               "BACK", UI_THEME_TEXT, UI_THEME_PANEL, UI_ALIGN_CENTER);
  ui_draw_text(68U, 20U, 124U, title, UI_THEME_ACCENT, UI_THEME_HEADER,
               UI_ALIGN_RIGHT);
}

bool ui_page_back_pressed(const ui_input_t *input) {
  return ui_input_hit(input, back_rect);
}
