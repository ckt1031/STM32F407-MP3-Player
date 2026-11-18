#include "ui/home.h"

#include "app_util.h"
#include "display/xpt2046.h"
#include "ui/bluetooth_test.h"
#include "ui/draw.h"
#include "ui/font8x16.h"
#include "ui/hardware_test.h"
#include "ui/music.h"
#include "ui/sd_info.h"
#include "ui/stm32_info.h"
#include "ui/theme.h"
#include "ui/touch_test.h"
#include <stddef.h>

#define HOME_TITLE_Y 8U
#define HOME_FOOTER_Y 304U

typedef struct {
  const char *line1;
  const char *line2;
  ui_rect_t rect;
  void (*open)(void);
} home_entry_t;

/* Each tile uses the same rectangle for drawing and touch input. */
static const home_entry_t entries[] = {
    {
        .line1 = "Music",
        .line2 = "Player",
        .rect = {.x = 8U, .y = 40U, .width = 108U, .height = 124U},
        .open = ui_open_music,
    },
    {
        .line1 = "SD Info",
        .rect = {.x = 124U, .y = 40U, .width = 108U, .height = 58U},
        .open = ui_open_sd_info,
    },
    {
        .line1 = "STM32 Info",
        .rect = {.x = 124U, .y = 106U, .width = 108U, .height = 58U},
        .open = ui_open_stm32_info,
    },
    {
        .line1 = "Bluetooth",
        .rect = {.x = 8U, .y = 172U, .width = 224U, .height = 58U},
        .open = ui_open_bluetooth_test,
    },
    {
        .line1 = "Hardware",
        .line2 = "Test",
        .rect = {.x = 8U, .y = 238U, .width = 108U, .height = 58U},
        .open = ui_open_hardware_test,
    },
    {
        .line1 = "Touch",
        .line2 = "Test",
        .rect = {.x = 124U, .y = 238U, .width = 108U, .height = 58U},
        .open = ui_open_touch_test,
    },
};

static bool displayed_reversed;

static void draw_footer(void) {
  displayed_reversed = xpt2046_orientation_reversed();
  ui_draw_text(0U, HOME_FOOTER_Y, ILI9341_WIDTH,
               displayed_reversed ? "XPT: REVERSED" : "XPT: DEFAULT",
               UI_THEME_MUTED, UI_THEME_BACKGROUND, UI_ALIGN_CENTER);
}

static void draw_tile(const home_entry_t *entry) {
  ui_rect_t rect = entry->rect;
  uint16_t text_height =
      entry->line2 == NULL ? UI_FONT8X16_HEIGHT : 2U * UI_FONT8X16_HEIGHT;
  uint16_t text_y = rect.y + (rect.height - text_height) / 2U;

  ui_draw_fill(rect.x, rect.y, rect.width, rect.height, UI_THEME_PANEL);
  ui_draw_border(rect.x, rect.y, rect.width, rect.height, 2U, UI_THEME_BORDER);
  ui_draw_text(rect.x, text_y, rect.width, entry->line1, UI_THEME_TEXT,
               UI_THEME_PANEL, UI_ALIGN_CENTER);
  if (entry->line2 != NULL) {
    ui_draw_text(rect.x, text_y + UI_FONT8X16_HEIGHT, rect.width,
                 entry->line2, UI_THEME_TEXT, UI_THEME_PANEL, UI_ALIGN_CENTER);
  }
}

static void home_draw(void) {
  ui_draw_fill(0U, 0U, ILI9341_WIDTH, ILI9341_HEIGHT, UI_THEME_BACKGROUND);
  ui_draw_fill(0U, 0U, ILI9341_WIDTH, 32U, UI_THEME_HEADER);
  ui_draw_text(0U, HOME_TITLE_Y, ILI9341_WIDTH, "Cool Music Player",
               UI_THEME_ACCENT, UI_THEME_HEADER, UI_ALIGN_CENTER);
  for (size_t i = 0U; i < APP_ARRAY_COUNT(entries); ++i) {
    draw_tile(&entries[i]);
  }
  draw_footer();
}

static void home_handle_input(const ui_input_t *input) {
  if (displayed_reversed != xpt2046_orientation_reversed()) {
    draw_footer();
  }
  for (size_t i = 0U; i < APP_ARRAY_COUNT(entries); ++i) {
    if (ui_input_hit(input, entries[i].rect)) {
      entries[i].open();
      return;
    }
  }
}

const ui_screen_t home_screen = {
    .draw = home_draw,
    .handle_input = home_handle_input,
};
