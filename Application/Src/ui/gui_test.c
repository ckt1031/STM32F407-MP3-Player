#include "ui/gui_test.h"

#include "app_util.h"
#include "display/ili9341.h"
#include "ui/draw.h"
#include "ui/page.h"
#include "ui/theme.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#define GUI_COLOR_BAR_Y 64U
#define GUI_COLOR_BAR_WIDTH 30U
#define GUI_COLOR_BAR_HEIGHT 64U
#define GUI_IRQ_INDICATOR_X 12U
#define GUI_IRQ_INDICATOR_Y 164U
#define GUI_IRQ_INDICATOR_SIZE 16U

static const uint16_t gui_color_bars[] = {
    ILI9341_RGB565(255, 0, 0),     ILI9341_RGB565(0, 255, 0),
    ILI9341_RGB565(0, 0, 255),     ILI9341_RGB565(255, 255, 0),
    ILI9341_RGB565(0, 255, 255),   ILI9341_RGB565(255, 0, 255),
    ILI9341_RGB565(255, 255, 255), ILI9341_RGB565(96, 96, 96),
};

static const ui_screen_t *gui_test_return_screen;
static bool displayed_irq_valid;
static bool displayed_irq_active;
static bool displayed_touch_valid;
static bool displayed_touch_active;
static int16_t displayed_touch_x;
static int16_t displayed_touch_y;

static void gui_color_bars_draw(void) {
  for (size_t i = 0U; i < APP_ARRAY_COUNT(gui_color_bars); ++i) {
    ui_draw_fill((uint16_t)(i * GUI_COLOR_BAR_WIDTH), GUI_COLOR_BAR_Y,
                 GUI_COLOR_BAR_WIDTH, GUI_COLOR_BAR_HEIGHT,
                 gui_color_bars[i]);
  }
}

static void gui_irq_draw(bool active) {
  if (displayed_irq_valid && active == displayed_irq_active) {
    return;
  }
  const char *text = active ? "TOUCH IRQ: LOW (ACTIVE)"
                            : "TOUCH IRQ: HIGH (IDLE)";
  ui_draw_fill(GUI_IRQ_INDICATOR_X, GUI_IRQ_INDICATOR_Y,
               GUI_IRQ_INDICATOR_SIZE, GUI_IRQ_INDICATOR_SIZE,
               active ? UI_THEME_FOCUS : UI_THEME_PANEL);
  ui_draw_text(36U, GUI_IRQ_INDICATOR_Y, 192U, text,
               active ? UI_THEME_FOCUS : UI_THEME_TEXT, UI_THEME_BACKGROUND,
               UI_ALIGN_LEFT);
  displayed_irq_active = active;
  displayed_irq_valid = true;
}

static void gui_touch_draw(const ui_input_t *input) {
  if (displayed_touch_valid && input->touch_active == displayed_touch_active &&
      input->touch_x == displayed_touch_x &&
      input->touch_y == displayed_touch_y) {
    return;
  }
  char text[32];
  snprintf(text, sizeof(text), "TOUCH: %s",
           input->touch_active ? "PRESSED" : "RELEASED");
  ui_draw_text(8U, 196U, 224U, text, UI_THEME_TEXT, UI_THEME_BACKGROUND,
               UI_ALIGN_LEFT);
  snprintf(text, sizeof(text), "X: %d   Y: %d", input->touch_x,
           input->touch_y);
  ui_draw_text(8U, 220U, 224U, text, UI_THEME_TEXT, UI_THEME_BACKGROUND,
               UI_ALIGN_LEFT);
  displayed_touch_active = input->touch_active;
  displayed_touch_x = input->touch_x;
  displayed_touch_y = input->touch_y;
  displayed_touch_valid = true;
}

static void gui_test_draw(void) {
  ui_page_draw("GUI Test");
  gui_color_bars_draw();
  ui_draw_text(0U, 132U, ILI9341_WIDTH, "RGB565 COLOR BARS", UI_THEME_MUTED,
               UI_THEME_BACKGROUND, UI_ALIGN_CENTER);
  ui_draw_text(0U, 272U, ILI9341_WIDTH, "TOUCH THE PANEL TO TEST",
               UI_THEME_MUTED, UI_THEME_BACKGROUND, UI_ALIGN_CENTER);
  displayed_irq_valid = false;
  displayed_touch_valid = false;
  gui_irq_draw(false);
  const ui_input_t initial = {0};
  gui_touch_draw(&initial);
}

static void gui_test_handle_input(const ui_input_t *input) {
  if (ui_page_back_clicked(input)) {
    ui_show_screen(gui_test_return_screen);
    return;
  }
  gui_irq_draw(input->touch_irq_active);
  gui_touch_draw(input);
}

static const ui_screen_t gui_test_screen = {
    .draw = gui_test_draw,
    .handle_input = gui_test_handle_input,
};

void ui_open_gui_test(const ui_screen_t *return_screen) {
  gui_test_return_screen = return_screen;
  displayed_irq_valid = false;
  displayed_touch_valid = false;
  ui_show_screen(&gui_test_screen);
}
