#include "ui/touch_test.h"

#include "display/ili9341.h"
#include "ui/draw.h"
#include "ui/font8x16.h"
#include "ui/home.h"
#include "ui/page.h"
#include "ui/screen.h"
#include "ui/theme.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#define TOUCH_MARKER_SIZE 9U
#define TOUCH_FOOTER_Y 280U

static char touch_state_text[32];
static char touch_xy_text[32];
static char touch_raw_text[32];
static char touch_filter_text[32];
static int16_t marker_x;
static int16_t marker_y;
static bool marker_visible;
static bool last_sampled;
static bool last_pressed;
static bool last_irq_active;
static uint16_t last_raw_x;
static uint16_t last_raw_y;
static uint16_t last_filtered_x;
static uint16_t last_filtered_y;
static int16_t last_x;
static int16_t last_y;

static uint16_t touch_marker_origin(int16_t coordinate, uint16_t limit) {
  int32_t origin = (int32_t)coordinate - (int32_t)(TOUCH_MARKER_SIZE / 2U);
  if (origin < 0) {
    return 0U;
  }
  if (origin > (int32_t)(limit - TOUCH_MARKER_SIZE)) {
    return limit - TOUCH_MARKER_SIZE;
  }
  return (uint16_t)origin;
}

static void touch_line(uint16_t y, const char *text) {
  ui_draw_text(8U, y, 224U, text, UI_THEME_TEXT, UI_THEME_BACKGROUND,
               UI_ALIGN_LEFT);
}

static void touch_footer_draw(void) {
  ui_draw_text(0U, TOUCH_FOOTER_Y, ILI9341_WIDTH, "TOUCH AND DRAG ANYWHERE",
               UI_THEME_MUTED, UI_THEME_BACKGROUND, UI_ALIGN_CENTER);
  ui_draw_text(0U, TOUCH_FOOTER_Y + UI_FONT8X16_HEIGHT, ILI9341_WIDTH,
               "X: 0-239   Y: 0-319", UI_THEME_MUTED, UI_THEME_BACKGROUND,
               UI_ALIGN_CENTER);
}

static void touch_marker_clear(void) {
  if (!marker_visible) {
    return;
  }
  uint16_t left = touch_marker_origin(marker_x, ILI9341_WIDTH);
  uint16_t top = touch_marker_origin(marker_y, ILI9341_HEIGHT);
  ui_draw_fill(left, top, TOUCH_MARKER_SIZE, TOUCH_MARKER_SIZE,
               UI_THEME_BACKGROUND);
  /* Restore footer text if the old marker covered it. */
  if (top < TOUCH_FOOTER_Y + 2U * UI_FONT8X16_HEIGHT &&
      top + TOUCH_MARKER_SIZE > TOUCH_FOOTER_Y) {
    touch_footer_draw();
  }
  marker_visible = false;
}

static void touch_marker_draw(int16_t x, int16_t y) {
  uint16_t top = touch_marker_origin(y, ILI9341_HEIGHT);
  /* Coordinates still update over the header. Keep the marker off it so
   * dragging near the title does not repaint the header on each sample. */
  if (top < UI_PAGE_HEADER_HEIGHT) {
    return;
  }
  marker_x = x;
  marker_y = y;
  marker_visible = true;
  uint16_t left = touch_marker_origin(x, ILI9341_WIDTH);
  ui_draw_fill(left, top, TOUCH_MARKER_SIZE, TOUCH_MARKER_SIZE,
               ILI9341_RGB565(255, 48, 48));
}

static void touch_status_refresh(const ui_input_t *input) {
  bool changed = input->touch_sampled != last_sampled ||
                 input->touch_pressed != last_pressed ||
                 input->touch_irq_active != last_irq_active ||
                 input->touch_raw_x != last_raw_x ||
                 input->touch_raw_y != last_raw_y ||
                 input->touch_filtered_x != last_filtered_x ||
                 input->touch_filtered_y != last_filtered_y ||
                 input->touch_x != last_x || input->touch_y != last_y;
  if (!changed) {
    return;
  }

  last_sampled = input->touch_sampled;
  last_pressed = input->touch_pressed;
  last_irq_active = input->touch_irq_active;
  last_raw_x = input->touch_raw_x;
  last_raw_y = input->touch_raw_y;
  last_filtered_x = input->touch_filtered_x;
  last_filtered_y = input->touch_filtered_y;
  last_x = input->touch_x;
  last_y = input->touch_y;

  touch_marker_clear();
  if (input->touch_sampled) {
    snprintf(touch_state_text, sizeof(touch_state_text), "%s  IRQ: %s",
             input->touch_active ? "PRESSED" : "RELEASED",
             input->touch_irq_active ? "LOW" : "HIGH");
    snprintf(touch_xy_text, sizeof(touch_xy_text), "X: %ld   Y: %ld",
             (long)input->touch_x, (long)input->touch_y);
    snprintf(touch_raw_text, sizeof(touch_raw_text), "RAW: %u, %u",
             (unsigned)input->touch_raw_x, (unsigned)input->touch_raw_y);
    snprintf(touch_filter_text, sizeof(touch_filter_text), "FILTER: %u, %u",
             (unsigned)input->touch_filtered_x,
             (unsigned)input->touch_filtered_y);
    touch_line(64U, touch_state_text);
    touch_line(88U, touch_xy_text);
    touch_line(112U, touch_raw_text);
    touch_line(136U, touch_filter_text);
    touch_marker_draw(input->touch_x, input->touch_y);
  } else {
    touch_line(64U, "WAITING FOR TOUCH");
    touch_line(88U, "IRQ: HIGH");
    touch_line(112U, "RAW: --, --");
    touch_line(136U, "FILTER: --, --");
  }
}

static void touch_test_draw(void) {
  ui_page_draw("Touch Test");
  ui_draw_text(8U, 64U, 224U, "WAITING FOR TOUCH", UI_THEME_TEXT,
               UI_THEME_BACKGROUND, UI_ALIGN_LEFT);
  ui_draw_text(8U, 88U, 224U, "IRQ: HIGH", UI_THEME_TEXT,
               UI_THEME_BACKGROUND, UI_ALIGN_LEFT);
  ui_draw_text(8U, 112U, 224U, "RAW: --, --", UI_THEME_TEXT,
               UI_THEME_BACKGROUND, UI_ALIGN_LEFT);
  ui_draw_text(8U, 136U, 224U, "FILTER: --, --", UI_THEME_TEXT,
               UI_THEME_BACKGROUND, UI_ALIGN_LEFT);
  touch_footer_draw();
}

static void touch_test_handle_input(const ui_input_t *input) {
  if (ui_page_back_pressed(input)) {
    ui_set_screen(&home_screen);
    return;
  }
  touch_status_refresh(input);
}

static const ui_screen_t touch_test_screen = {
    .draw = touch_test_draw,
    .handle_input = touch_test_handle_input,
};

void ui_open_touch_test(void) {
  marker_visible = false;
  last_sampled = false;
  ui_set_screen(&touch_test_screen);
}
