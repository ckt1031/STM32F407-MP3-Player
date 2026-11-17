#include "ui/hardware_test.h"

#include "app_util.h"
#include "cmsis_os2.h"
#include "display/ili9341.h"
#include "gpio/gpio_buttons.h"
#include "gpio/gpio_rotatary_enc.h"
#include "ui/draw.h"
#include "ui/home.h"
#include "ui/page.h"
#include "ui/screen.h"
#include "ui/theme.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#define HW_ENCODER_MAX 100
#define HW_STATUS_MS 1000U
#define HW_BUTTON_COUNT 4U
#define HW_BUTTON_WIDTH 58U
#define HW_BUTTON_Y 128U
#define HW_BUTTON_STATUS_Y 148U
#define HW_COLOR_BAR_Y 56U
#define HW_COLOR_BAR_WIDTH 30U
#define HW_COLOR_BAR_HEIGHT 64U
#define HW_PRESSED_COLOR ILI9341_RGB565(0, 255, 0)

static const char *const hw_button_names[HW_BUTTON_COUNT] = {
    "PE0", "PE1", "PE2", "PE3"};
static const char *const hw_button_console[HW_BUTTON_COUNT] = {
    "Play", "Speed", "Previous", "Next"};
static const uint16_t hw_button_x[HW_BUTTON_COUNT] = {
    1U, 61U, 121U, 181U};
static const uint16_t hw_color_bars[] = {
    ILI9341_RGB565(255, 0, 0),     ILI9341_RGB565(0, 255, 0),
    ILI9341_RGB565(0, 0, 255),     ILI9341_RGB565(255, 255, 0),
    ILI9341_RGB565(0, 255, 255),   ILI9341_RGB565(255, 0, 255),
    ILI9341_RGB565(255, 255, 255), ILI9341_RGB565(96, 96, 96),
};
static const ui_rect_t hw_left_rect = {
    .x = 28U,
    .y = 212U,
    .width = 80U,
    .height = 44U,
};
static const ui_rect_t hw_right_rect = {
    .x = 132U,
    .y = 212U,
    .width = 80U,
    .height = 44U,
};
static bool hw_button_active[HW_BUTTON_COUNT];
static uint32_t hw_button_until[HW_BUTTON_COUNT];
static uint32_t hw_touch_status_until;
static int32_t hw_encoder_partial;
static int32_t hw_encoder_value;
static char hw_encoder_text[20];
static char hw_touch_status[32];

static void hw_encoder_draw(void) {
  snprintf(hw_encoder_text, sizeof(hw_encoder_text), "%ld / %d",
           (long)hw_encoder_value, HW_ENCODER_MAX);
  ui_draw_text(152U, 180U, 80U, hw_encoder_text, UI_THEME_TEXT,
               UI_THEME_BACKGROUND, UI_ALIGN_RIGHT);
}

static void hw_button_column_draw(size_t index) {
  bool pressed = hw_button_active[index];
  ui_draw_text(hw_button_x[index], HW_BUTTON_Y, HW_BUTTON_WIDTH,
               hw_button_names[index], UI_THEME_TEXT, UI_THEME_BACKGROUND,
               UI_ALIGN_CENTER);
  ui_draw_text(hw_button_x[index], HW_BUTTON_STATUS_Y, HW_BUTTON_WIDTH,
               pressed ? "PRESSED" : "WAITING",
               pressed ? HW_PRESSED_COLOR : UI_THEME_MUTED,
               UI_THEME_BACKGROUND,
               UI_ALIGN_CENTER);
}

static void hw_color_bars_draw(void) {
  for (size_t i = 0U; i < APP_ARRAY_COUNT(hw_color_bars); ++i) {
    ui_draw_fill((uint16_t)(i * HW_COLOR_BAR_WIDTH), HW_COLOR_BAR_Y,
                 HW_COLOR_BAR_WIDTH, HW_COLOR_BAR_HEIGHT, hw_color_bars[i]);
  }
}

static void hw_touch_status_draw(void) {
  ui_draw_text(0U, 280U, ILI9341_WIDTH, hw_touch_status, UI_THEME_MUTED,
               UI_THEME_BACKGROUND, UI_ALIGN_CENTER);
}

static void hw_button_draw(ui_rect_t rect, const char *text) {
  ui_draw_fill(rect.x, rect.y, rect.width, rect.height, UI_THEME_PANEL);
  ui_draw_border(rect.x, rect.y, rect.width, rect.height, 2U,
                 UI_THEME_BORDER);
  ui_draw_text(rect.x, (uint16_t)(rect.y + 14U), rect.width, text,
               UI_THEME_TEXT, UI_THEME_PANEL, UI_ALIGN_CENTER);
}

static void hardware_test_draw(void) {
  ui_page_draw("Hardware Test");
  hw_color_bars_draw();
  for (size_t i = 0U; i < HW_BUTTON_COUNT; ++i) {
    hw_button_active[i] = false;
    hw_button_column_draw(i);
  }
  ui_draw_text(12U, 180U, 128U, "E11 ENCODER", UI_THEME_TEXT,
               UI_THEME_BACKGROUND, UI_ALIGN_LEFT);
  hw_encoder_draw();
  hw_touch_status_draw();
  hw_button_draw(hw_left_rect, "LEFT");
  hw_button_draw(hw_right_rect, "RIGHT");
  gpio_rotatary_enc_snapshot();
}

static void hw_show_touch_status(const char *text) {
  snprintf(hw_touch_status, sizeof(hw_touch_status), "%s", text);
  hw_touch_status_until = osKernelGetTickCount() + APP_MS_TO_TICKS(HW_STATUS_MS);
  hw_touch_status_draw();
  printf("Hardware test button pressed: %s\r\n", text);
}

static void hw_touch_status_reset(void) {
  snprintf(hw_touch_status, sizeof(hw_touch_status), "%s",
           "CHOOSE A TOUCH BUTTON");
  hw_touch_status_until = 0U;
  hw_touch_status_draw();
}

static void hardware_test_handle_input(const ui_input_t *input) {
  if (ui_page_back_pressed(input)) {
    ui_set_screen(&home_screen);
    return;
  }

  uint32_t now = osKernelGetTickCount();
  size_t pressed_index = HW_BUTTON_COUNT;
  if (input->play) {
    pressed_index = 0U;
  } else if (input->speed) {
    pressed_index = 1U;
  } else if (input->previous) {
    pressed_index = 2U;
  } else if (input->next) {
    pressed_index = 3U;
  }
  if (pressed_index < HW_BUTTON_COUNT) {
    hw_button_active[pressed_index] = true;
    hw_button_until[pressed_index] = now + APP_MS_TO_TICKS(HW_STATUS_MS);
    hw_button_column_draw(pressed_index);
    printf("Hardware test button pressed: %s\r\n",
           hw_button_console[pressed_index]);
  }
  for (size_t i = 0U; i < HW_BUTTON_COUNT; ++i) {
    if (hw_button_active[i] && now >= hw_button_until[i]) {
      hw_button_active[i] = false;
      hw_button_column_draw(i);
    }
  }

  if (input->encoder_delta != 0) {
    int32_t value = gpio_rotatary_enc_adjust(
        hw_encoder_value, input->encoder_delta, &hw_encoder_partial, 0,
        HW_ENCODER_MAX);
    if (value != hw_encoder_value) {
      hw_encoder_value = value;
      hw_encoder_draw();
    }
  }

  if (ui_input_hit(input, hw_left_rect)) {
    hw_show_touch_status("LEFT");
  } else if (ui_input_hit(input, hw_right_rect)) {
    hw_show_touch_status("RIGHT");
  }
  if (hw_touch_status_until != 0U && now >= hw_touch_status_until) {
    hw_touch_status_reset();
  }
}

static const ui_screen_t hardware_test_screen = {
    .draw = hardware_test_draw,
    .handle_input = hardware_test_handle_input,
};

void ui_open_hardware_test(void) {
  hw_encoder_partial = 0;
  hw_encoder_value = 0;
  hw_touch_status_until = 0U;
  snprintf(hw_touch_status, sizeof(hw_touch_status), "%s",
           "CHOOSE A TOUCH BUTTON");
  for (size_t i = 0U; i < HW_BUTTON_COUNT; ++i) {
    hw_button_active[i] = false;
    hw_button_until[i] = 0U;
  }
  ui_set_screen(&hardware_test_screen);
}
