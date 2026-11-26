#include "ui/page.h"

#include "display/ili9341.h"
#include "ui/button.h"
#include "ui/draw.h"
#include "ui/theme.h"

/* A 40-pixel square centred in the header's 56 pixels. */
static ui_button_t back_button = {
    .rect = {8U, 8U, 40U, 40U},
    .face = UI_THEME_PANEL,
};

/* A left arrow built from the same pixel triangle as the transport icons, so
 * the header needs no glyph or bitmap asset. */
static void page_back_arrow_draw(void) {
  const ui_rect_t rect = back_button.rect;
  const uint16_t center_y = (uint16_t)(rect.y + rect.height / 2U);
  const uint16_t head_x = (uint16_t)(rect.x + rect.width / 2U - 9U);
  for (uint16_t column = 0U; column < 8U; ++column) {
    uint16_t inset = 7U - column;
    ui_draw_fill((uint16_t)(head_x + column),
                 (uint16_t)(center_y - 8U + inset), 1U,
                 (uint16_t)(16U - 2U * inset), UI_THEME_TEXT);
  }
  ui_draw_fill((uint16_t)(head_x + 5U), (uint16_t)(center_y - 1U), 13U, 3U,
               UI_THEME_TEXT);
}

void ui_page_draw_back(void) {
  ui_button_draw_frame(&back_button);
  page_back_arrow_draw();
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
