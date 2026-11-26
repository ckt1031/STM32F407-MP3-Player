#include "music_internal.h"

#include "display/ili9341.h"
#include "ui/button.h"
#include "ui/draw.h"
#include "ui/page.h"
#include "ui/theme.h"
#include <stdint.h>
#include <stdio.h>

#define MUSIC_ROW_X 12U
#define MUSIC_ROW_WIDTH 216U
#define MUSIC_ROW_HEIGHT 44U
#define MUSIC_ROW_STEP 48U
#define MUSIC_ROW_TOP 64U

static ui_button_t library_previous_button = {
    .rect = {8U, 268U, 64U, 40U},
    .face = UI_THEME_PANEL,
};
static ui_button_t library_next_button = {
    .rect = {168U, 268U, 64U, 40U},
    .face = UI_THEME_PANEL,
};
static ui_button_t library_row_buttons[STORAGE_PAGE_SIZE];

static void music_library_draw(void);
static void music_library_handle_input(const ui_input_t *input);

static void music_library_draw(void) {
  ui_draw_fill(0U, 0U, ILI9341_WIDTH, ILI9341_HEIGHT, UI_THEME_BACKGROUND);
  ui_draw_fill(0U, 0U, ILI9341_WIDTH, UI_PAGE_HEADER_HEIGHT, UI_THEME_HEADER);
  ui_draw_text(0U, 20U, ILI9341_WIDTH, "Music Player", UI_THEME_ACCENT,
               UI_THEME_HEADER, UI_ALIGN_CENTER);
  music_settings_button_draw();
  const storage_result_t *result = storage_result();
  const char *message = NULL;
  if (music_state.scan_pending) {
    message = "LOADING MUSIC...";
  } else if (music_state.scan_start_failed) {
    message = "UNABLE TO START SD SCAN";
  } else if (result->folder_missing) {
    message = "MUSIC FOLDER NOT FOUND";
  } else if (result->error) {
    message = result->restart_required ? "SD READ ERROR - RESTART"
                                       : "UNABLE TO READ SD CARD";
  } else if (result->count == 0U) {
    message = "NO MP3 FILES IN MUSIC";
  }

  if (message != NULL) {
    for (size_t i = 0U; i < STORAGE_PAGE_SIZE; ++i) {
      library_row_buttons[i].pressed = false;
      library_row_buttons[i].rect.height = 0U;
    }
    ui_draw_fill(MUSIC_ROW_X, MUSIC_ROW_TOP, MUSIC_ROW_WIDTH, MUSIC_ROW_HEIGHT,
                 UI_THEME_PANEL);
    ui_draw_text(MUSIC_ROW_X, MUSIC_ROW_TOP + 14U, MUSIC_ROW_WIDTH, message,
                 UI_THEME_TEXT, UI_THEME_PANEL, UI_ALIGN_CENTER);
  } else {
    for (size_t i = 0U; i < result->count; ++i) {
      uint16_t y = (uint16_t)(MUSIC_ROW_TOP + i * MUSIC_ROW_STEP);
      ui_button_t *row = &library_row_buttons[i];
      row->rect = (ui_rect_t){
          .x = MUSIC_ROW_X,
          .y = y,
          .width = MUSIC_ROW_WIDTH,
          .height = MUSIC_ROW_HEIGHT,
      };
      row->face = UI_THEME_PANEL;
      ui_button_draw_frame(row);
      ui_draw_text(MUSIC_ROW_X + 6U, (uint16_t)(y + 14U), MUSIC_ROW_WIDTH - 12U,
                   result->names[i], UI_THEME_TEXT, UI_THEME_PANEL,
                   UI_ALIGN_LEFT);
    }
    for (size_t i = result->count; i < STORAGE_PAGE_SIZE; ++i) {
      library_row_buttons[i].pressed = false;
      library_row_buttons[i].rect.height = 0U;
    }
  }

  ui_button_draw(&library_previous_button, "PREV", UI_THEME_TEXT);
  ui_button_draw(&library_next_button, "NEXT", UI_THEME_TEXT);
  char page_text[16];
  snprintf(page_text, sizeof(page_text), "PAGE %u",
           (unsigned)(music_state.page + 1U));
  ui_draw_text(72U, 280U, 96U, page_text, UI_THEME_MUTED, UI_THEME_BACKGROUND,
               UI_ALIGN_CENTER);
}

static void music_library_handle_input(const ui_input_t *input) {
  if (music_settings_button_update(input)) {
    music_settings_open(&music_library_screen);
    return;
  }
  if (ui_button_update(&library_previous_button, input) && music_state.page > 0U) {
    music_library_open(music_state.page - 1U);
    return;
  }
  if (ui_button_update(&library_next_button, input) &&
      !music_state.scan_pending && !music_state.scan_start_failed &&
      storage_result()->has_next && music_state.page < UINT32_MAX - 1U) {
    music_library_open(music_state.page + 1U);
    return;
  }
  const storage_result_t *result = storage_result();
  if (!music_state.scan_pending && !music_state.scan_start_failed &&
      result->page == music_state.page && !result->error && result->count > 0U) {
    for (size_t i = 0U; i < result->count; ++i) {
      if (ui_button_update(&library_row_buttons[i], input)) {
        music_controller_select(i);
        return;
      }
    }
  } else {
    for (size_t i = 0U; i < STORAGE_PAGE_SIZE; ++i) {
      library_row_buttons[i].pressed = false;
    }
  }
}

const ui_screen_t music_library_screen = {
    .draw = music_library_draw,
    .handle_input = music_library_handle_input,
};

void music_library_open(uint32_t requested_page) {
  music_state.page = requested_page;
  music_state.scan_start_failed = false;
  if (!music_state.scan_pending) {
    music_state.scan_page = requested_page;
    music_state.scan_pending = storage_request(requested_page);
    music_state.scan_start_failed = !music_state.scan_pending;
  }
  ui_show_screen(&music_library_screen);
}
