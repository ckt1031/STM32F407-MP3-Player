#include "ui/home.h"

#include "display/xpt2046.h"
#include "ui/button.h"
#include "ui/draw.h"
#include "ui/font8x16.h"
#include "ui/music.h"
#include "ui/theme.h"

#define HOME_TITLE_Y 8U
#define HOME_FOOTER_Y 304U

static ui_button_t music_tile = {
    .rect = {8U, 40U, 224U, 124U},
    .face = UI_THEME_PANEL,
};

static void draw_footer(void) {
  ui_draw_text(0U, HOME_FOOTER_Y, ILI9341_WIDTH,
               XPT2046_REVERSED_DEFAULT ? "XPT: REVERSED" : "XPT: DEFAULT",
               UI_THEME_MUTED, UI_THEME_BACKGROUND, UI_ALIGN_CENTER);
}

static void draw_music_tile(void) {
  const ui_rect_t rect = music_tile.rect;
  uint16_t text_y = rect.y + (rect.height - 2U * UI_FONT8X16_HEIGHT) / 2U;

  ui_button_draw_frame(&music_tile);
  ui_draw_text(rect.x, text_y, rect.width, "Music", UI_THEME_TEXT,
               UI_THEME_PANEL, UI_ALIGN_CENTER);
  ui_draw_text(rect.x, text_y + UI_FONT8X16_HEIGHT, rect.width, "Player",
               UI_THEME_TEXT, UI_THEME_PANEL, UI_ALIGN_CENTER);
}

static void home_draw(void) {
  ui_draw_fill(0U, 0U, ILI9341_WIDTH, ILI9341_HEIGHT, UI_THEME_BACKGROUND);
  ui_draw_fill(0U, 0U, ILI9341_WIDTH, 32U, UI_THEME_HEADER);
  ui_draw_text(0U, HOME_TITLE_Y, ILI9341_WIDTH, "Cool Music Player",
               UI_THEME_ACCENT, UI_THEME_HEADER, UI_ALIGN_CENTER);
  draw_music_tile();
  draw_footer();
}

static void home_handle_input(const ui_input_t *input) {
  if (ui_button_update(&music_tile, input)) {
    ui_open_music();
  }
}

const ui_screen_t home_screen = {
    .draw = home_draw,
    .handle_input = home_handle_input,
};
