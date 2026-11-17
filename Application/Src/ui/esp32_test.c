#include "ui/esp32_test.h"

#include "ble/ble_event.h"
#include "display/ili9341.h"
#include "ui/draw.h"
#include "ui/home.h"
#include "ui/page.h"
#include "ui/screen.h"
#include "ui/theme.h"
#include <stdbool.h>

static const ui_rect_t led_switch_rect = {
    .x = 156U,
    .y = 84U,
    .width = 68U,
    .height = 36U,
};
static bool led_on;

static void led_switch_draw(void) {
  ui_draw_fill(led_switch_rect.x, led_switch_rect.y, led_switch_rect.width,
               led_switch_rect.height,
               led_on ? UI_THEME_FOCUS : UI_THEME_PANEL);
  ui_draw_border(led_switch_rect.x, led_switch_rect.y, led_switch_rect.width,
                 led_switch_rect.height, 2U, UI_THEME_BORDER);
  ui_draw_fill(led_on ? 192U : 160U, 90U, 28U, 24U, UI_THEME_TEXT);
  ui_draw_text(0U, 132U, ILI9341_WIDTH, led_on ? "LED REQUEST: ON" :
                                                   "LED REQUEST: OFF",
               UI_THEME_MUTED, UI_THEME_BACKGROUND, UI_ALIGN_CENTER);
}

static void esp32_test_draw(void) {
  ui_page_draw("ESP32 Test");
  ui_draw_text(12U, 94U, 136U, "ESP32 LED", UI_THEME_TEXT,
               UI_THEME_BACKGROUND, UI_ALIGN_LEFT);
  led_switch_draw();
}

static void esp32_test_handle_input(const ui_input_t *input) {
  if (ui_page_back_pressed(input)) {
    ui_set_screen(&home_screen);
    return;
  }
  if (ui_input_hit(input, led_switch_rect) ||
      (input->play && input->navigation_mode)) {
    led_on = !led_on;
    ble_event_request_led(led_on);
    led_switch_draw();
  }
}

static const ui_screen_t esp32_test_screen = {
    .draw = esp32_test_draw,
    .handle_input = esp32_test_handle_input,
};

void ui_open_esp32_test(void) {
  ui_set_screen(&esp32_test_screen);
}
