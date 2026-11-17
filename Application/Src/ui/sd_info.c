#include "ui/sd_info.h"

#include "app_util.h"
#include "display/ili9341.h"
#include "storage.h"
#include "ui/draw.h"
#include "ui/home.h"
#include "ui/page.h"
#include "ui/screen.h"
#include "ui/theme.h"
#include <stdint.h>
#include <stdio.h>

#define SD_INFO_ROW_X 14U
#define SD_INFO_NAME_WIDTH 90U
#define SD_INFO_VALUE_X 108U
#define SD_INFO_VALUE_WIDTH 118U
#define SD_INFO_FIRST_Y 72U
#define SD_INFO_ROW_STEP 36U
#define SD_INFO_KB_PER_MB 1024U
#define SD_INFO_KB_PER_GB (SD_INFO_KB_PER_MB * 1024U)

static const char *const sd_info_names[] = {"File system", "Total", "Free",
                                            "Used"};
static char sd_info_values[APP_ARRAY_COUNT(sd_info_names)][24];
static const char *sd_info_status;

static void sd_info_value_draw(size_t index) {
  ui_draw_text(SD_INFO_VALUE_X,
               (uint16_t)(SD_INFO_FIRST_Y + index * SD_INFO_ROW_STEP),
               SD_INFO_VALUE_WIDTH, sd_info_values[index], UI_THEME_TEXT,
               UI_THEME_BACKGROUND, UI_ALIGN_RIGHT);
}

static void sd_info_set_value(size_t index, const char *text) {
  snprintf(sd_info_values[index], sizeof(sd_info_values[index]), "%s", text);
  sd_info_value_draw(index);
}

static void sd_info_set_status(const char *text) {
  sd_info_status = text;
  ui_draw_text(0U, 238U, ILI9341_WIDTH, sd_info_status, UI_THEME_MUTED,
               UI_THEME_BACKGROUND, UI_ALIGN_CENTER);
}

static void sd_info_format_size(char *text, size_t size, uint32_t kb) {
  if (kb >= SD_INFO_KB_PER_GB) {
    uint32_t whole = kb / SD_INFO_KB_PER_GB;
    uint32_t hundredths = ((kb % SD_INFO_KB_PER_GB) * 100U) / SD_INFO_KB_PER_GB;
    snprintf(text, size, "%lu.%02lu GB", (unsigned long)whole,
             (unsigned long)hundredths);
  } else {
    snprintf(text, size, "%lu MB", (unsigned long)(kb / SD_INFO_KB_PER_MB));
  }
}

static void sd_info_clear(void) {
  for (size_t i = 0U; i < APP_ARRAY_COUNT(sd_info_values); ++i) {
    sd_info_set_value(i, "--");
  }
}

static void sd_info_show_result(void) {
  const storage_card_info_t *info = storage_info_result();
  if (info->failed) {
    sd_info_clear();
    sd_info_set_status("SD CARD UNAVAILABLE");
    return;
  }

  char text[24];
  sd_info_set_value(0U, info->filesystem_name);
  sd_info_format_size(text, sizeof(text), info->total_kb);
  sd_info_set_value(1U, text);
  sd_info_format_size(text, sizeof(text), info->free_kb);
  sd_info_set_value(2U, text);
  sd_info_format_size(text, sizeof(text), info->total_kb - info->free_kb);
  sd_info_set_value(3U, text);
  sd_info_set_status("SD CARD READY");
}

static void sd_info_draw(void) {
  ui_page_draw("SD Info");
  for (size_t i = 0U; i < APP_ARRAY_COUNT(sd_info_names); ++i) {
    uint16_t y = (uint16_t)(SD_INFO_FIRST_Y + i * SD_INFO_ROW_STEP);
    ui_draw_text(SD_INFO_ROW_X, y, SD_INFO_NAME_WIDTH, sd_info_names[i],
                 UI_THEME_MUTED, UI_THEME_BACKGROUND, UI_ALIGN_LEFT);
    sd_info_value_draw(i);
  }
  sd_info_set_status(sd_info_status);
}

static void sd_info_handle_input(const ui_input_t *input) {
  if (ui_page_back_pressed(input)) {
    ui_set_screen(&home_screen);
    return;
  }
  if (input->storage_info_ready) {
    sd_info_show_result();
  }
}

static const ui_screen_t sd_info_screen = {
    .draw = sd_info_draw,
    .handle_input = sd_info_handle_input,
};

void ui_open_sd_info(void) {
  sd_info_clear();
  sd_info_status = "READING SD CARD...";
  ui_set_screen(&sd_info_screen);
  if (!storage_request_info()) {
    sd_info_set_status("UNABLE TO START SD READ");
  }
}
