#include "ui/home.h"

#include "gpio/gpio_rotatary_enc.h"
#include "ui/draw.h"
#include "ui/esp32_test.h"
#include "ui/hardware_test.h"
#include "ui/music.h"
#include "ui/sd_info.h"
#include "ui/stm32_info.h"
#include "ui/theme.h"
#include "ui/touch_test.h"
#include <stddef.h>

#define HOME_COUNT 6U
#define HOME_MARGIN 8U
#define HOME_GAP 8U
#define HOME_TITLE_Y 8U
#define HOME_MENU_TOP 40U
#define HOME_MENU_BOTTOM 296U
#define HOME_MENU_ROWS 4U
#define HOME_FOOTER_Y 304U

typedef struct {
  const char *line1;
  const char *line2;
  uint8_t column;
  uint8_t row;
  uint8_t columns;
  uint8_t rows;
} home_entry_t;

static const home_entry_t entries[HOME_COUNT] = {
    {"Music", "Player", 0U, 0U, 1U, 2U},
    {"SD Info", NULL, 1U, 0U, 1U, 1U},
    {"STM32 Info", NULL, 1U, 1U, 1U, 1U},
    {"ESP32 Test", NULL, 0U, 2U, 2U, 1U},
    {"Hardware", "Test", 0U, 3U, 1U, 1U},
    {"Touch", "Test", 1U, 3U, 1U, 1U},
};

static int32_t focus_index;
static int32_t encoder_partial_counts;

static ui_rect_t entry_rect(size_t index) {
  const uint16_t menu_width = ILI9341_WIDTH - 2U * HOME_MARGIN;
  const uint16_t menu_height = HOME_MENU_BOTTOM - HOME_MENU_TOP;
  const uint16_t column_width = (menu_width - HOME_GAP) / 2U;
  const uint16_t row_height =
      (menu_height - (HOME_MENU_ROWS - 1U) * HOME_GAP) / HOME_MENU_ROWS;
  const home_entry_t *entry = &entries[index];

  ui_rect_t rect = {
      .x = (uint16_t)(HOME_MARGIN + entry->column * (column_width + HOME_GAP)),
      .y = (uint16_t)(HOME_MENU_TOP + entry->row * (row_height + HOME_GAP)),
      .width = entry->columns == 2U ? menu_width : column_width,
      .height = (uint16_t)(entry->rows * (row_height + HOME_GAP) - HOME_GAP),
  };
  return rect;
}

static void draw_footer(void) {
  const char *text = ui_navigation_mode()
                         ? "ENC: NAV   PLAY: OPEN"
                         : "TOUCH MENU   HOLD SPEED: NAV";
  ui_draw_text(0U, HOME_FOOTER_Y, ILI9341_WIDTH, text, UI_THEME_MUTED,
               UI_THEME_BACKGROUND, UI_ALIGN_CENTER);
}

static void draw_tile_border(size_t index, bool focused) {
  ui_rect_t rect = entry_rect(index);
  ui_draw_border(rect.x, rect.y, rect.width, rect.height, 3U,
                 focused ? UI_THEME_FOCUS : UI_THEME_PANEL);
  if (!focused) {
    ui_draw_border(rect.x, rect.y, rect.width, rect.height, 2U,
                   UI_THEME_BORDER);
  }
}

static void draw_tile(size_t index) {
  ui_rect_t rect = entry_rect(index);
  const home_entry_t *entry = &entries[index];

  ui_draw_fill(rect.x, rect.y, rect.width, rect.height, UI_THEME_PANEL);
  draw_tile_border(index,
                   ui_navigation_mode() && index == (size_t)focus_index);

  uint16_t text_y;
  if (entry->line2 == NULL) {
    text_y = (uint16_t)(rect.y + (rect.height - 16U) / 2U);
  } else {
    text_y = (uint16_t)(rect.y + (rect.height - 32U) / 2U);
  }
  ui_draw_text(rect.x, text_y, rect.width, entry->line1, UI_THEME_TEXT,
               UI_THEME_PANEL, UI_ALIGN_CENTER);
  if (entry->line2 != NULL) {
    ui_draw_text(rect.x, (uint16_t)(text_y + 16U), rect.width, entry->line2,
                 UI_THEME_TEXT, UI_THEME_PANEL, UI_ALIGN_CENTER);
  }
}

static void home_draw(void) {
  ui_draw_fill(0U, 0U, ILI9341_WIDTH, ILI9341_HEIGHT, UI_THEME_BACKGROUND);
  ui_draw_fill(0U, 0U, ILI9341_WIDTH, 32U, UI_THEME_HEADER);
  ui_draw_text(0U, HOME_TITLE_Y, ILI9341_WIDTH, "Cool Music Player",
               UI_THEME_ACCENT, UI_THEME_HEADER, UI_ALIGN_CENTER);
  for (size_t i = 0U; i < HOME_COUNT; ++i) {
    draw_tile(i);
  }
  draw_footer();
}

static int32_t hit_test(int16_t x, int16_t y) {
  if (x < 0 || y < 0) {
    return -1;
  }
  for (size_t i = 0U; i < HOME_COUNT; ++i) {
    ui_rect_t rect = entry_rect(i);
    if ((uint16_t)x >= rect.x && (uint16_t)x < rect.x + rect.width &&
        (uint16_t)y >= rect.y && (uint16_t)y < rect.y + rect.height) {
      return (int32_t)i;
    }
  }
  return -1;
}

static void move_focus(int32_t new_focus) {
  if (new_focus == focus_index) {
    return;
  }
  size_t old_focus = (size_t)focus_index;
  focus_index = new_focus;
  draw_tile_border(old_focus, false);
  draw_tile_border((size_t)focus_index, true);
}

static void toggle_navigation_mode(void) {
  encoder_partial_counts = 0;
  ui_navigation_toggle();
}

static void open_entry(size_t index) {
  switch (index) {
  case 0U:
    ui_open_music();
    break;
  case 1U:
    ui_open_sd_info();
    break;
  case 2U:
    ui_open_stm32_info();
    break;
  case 3U:
    ui_open_esp32_test();
    break;
  case 4U:
    ui_open_hardware_test();
    break;
  default:
    ui_open_touch_test();
    break;
  }
}

static void home_handle_input(const ui_input_t *input) {
  if (input->touch_pressed) {
    int32_t index = hit_test(input->touch_x, input->touch_y);
    if (index >= 0) {
      open_entry((size_t)index);
      return;
    }
  }

  if (input->speed_hold) {
    toggle_navigation_mode();
    return;
  }

  if (!input->navigation_mode) {
    return;
  }

  if (input->encoder_delta != 0) {
    int32_t next = gpio_rotatary_enc_adjust(
        focus_index, input->encoder_delta, &encoder_partial_counts, 0,
        HOME_COUNT - 1U);
    move_focus(next);
  }
  if (input->play) {
    open_entry((size_t)focus_index);
  }
}

const ui_screen_t home_screen = {
    .draw = home_draw,
    .handle_input = home_handle_input,
};
