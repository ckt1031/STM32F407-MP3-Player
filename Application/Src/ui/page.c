#include "ui/page.h"

#include "display/ili9341.h"
#include "ui/button.h"
#include "ui/draw.h"
#include "ui/theme.h"

static ui_button_t back_button = {
    .rect = {8U, 8U, 52U, 44U},
    .face = UI_THEME_PANEL,
};

void ui_page_draw_back(void) {
  ui_button_draw(&back_button, "BACK", UI_THEME_TEXT);
}

void ui_page_draw(const char *title) {
  ui_draw_fill(0U, 0U, ILI9341_WIDTH, ILI9341_HEIGHT, UI_THEME_BACKGROUND);
  ui_draw_fill(0U, 0U, ILI9341_WIDTH, UI_PAGE_HEADER_HEIGHT, UI_THEME_HEADER);
  ui_page_draw_back();
  ui_draw_text(68U, 20U, 124U, title, UI_THEME_ACCENT, UI_THEME_HEADER,
               UI_ALIGN_RIGHT);
}

bool ui_page_back_clicked(const ui_input_t *input) {
  return ui_button_update(&back_button, input);
}
