#include "gui/pages/gui_hardware_test.h"

#include "gpio/gpio_buttons.h"
#include "gpio/gpio_rotatary_enc.h"
#include <stdio.h>

#define ENCODER_VALUE_MAX 100
#define BUTTON_STATUS_MS 1000U

extern lv_obj_t *hardware_test;

static const uint16_t button_pins[] = {GPIO_BUTTON_PLAY, GPIO_BUTTON_SPEED,
                                       GPIO_BUTTON_PREV, GPIO_BUTTON_NEXT};
static const char *const button_names[] = {"Play (PE0)", "Speed (PE1)",
                                           "Previous (PE2)", "Next (PE3)"};
static lv_obj_t *button_status[4];
static lv_timer_t *button_timers[4];
/* Encoder value, partial steps, and counter snapshot belong to the UI task. */
static lv_obj_t *encoder_status;
static int32_t encoder_partial_counts;
static int32_t encoder_value;
static char touch_coordinate_text[32];

static void gui_hardware_test_encoder_update(int32_t delta) {
  int32_t value = gpio_rotatary_enc_adjust(
      encoder_value, delta, &encoder_partial_counts, 0, ENCODER_VALUE_MAX);

  if (value != encoder_value) {
    encoder_value = value;
    lv_label_set_text_fmt(encoder_status, "%d / %d", (int)encoder_value,
                          ENCODER_VALUE_MAX);
  }
}

static void gui_hardware_test_button_timeout(lv_timer_t *timer) {
  lv_label_set_text_static(lv_timer_get_user_data(timer), "Waiting");
  lv_obj_set_style_text_color(lv_timer_get_user_data(timer), lv_color_black(), 0);
  lv_timer_pause(timer);
}

static void gui_hardware_test_back(lv_event_t *event) {
  lv_screen_load(lv_event_get_user_data(event));
}

static void gui_hardware_test_clicked(lv_event_t *event) {
  // Only when the page is active.
  if (lv_scr_act() != hardware_test) {
    return;
  }

  lv_obj_t *status = lv_event_get_user_data(event);
  lv_obj_t *button = lv_event_get_target(event);
  lv_obj_t *label = lv_obj_get_child(button, 0);
  lv_label_set_text(status, lv_label_get_text(label));

  printf("GUI test button pressed: %s\r\n", lv_label_get_text(label));
}

static void gui_hardware_test_touch_update(lv_event_t *event) {
  lv_point_t point;
  lv_indev_get_point(lv_indev_active(), &point);
  snprintf(touch_coordinate_text, sizeof(touch_coordinate_text),
           "X: %d Y: %d", (int)point.x, (int)point.y);
  lv_label_set_text_static(lv_event_get_user_data(event),
                           touch_coordinate_text);
}

void gui_hardware_test_handle_input(uint32_t flags, int32_t encoder_delta) {
  // Only when the page is active.
  if (lv_scr_act() != hardware_test) {
    return;
  }

  for (size_t i = 0; i < sizeof(button_pins) / sizeof(button_pins[0]); ++i) {
    if ((flags & button_pins[i]) != 0U) {
      lv_label_set_text_static(button_status[i], "Pressed");
      lv_obj_set_style_text_color(button_status[i],
                                  lv_palette_main(LV_PALETTE_GREEN), 0);

      lv_timer_reset(button_timers[i]);
      lv_timer_resume(button_timers[i]);

      printf("Hardware test button pressed: %s\r\n", button_names[i]);
    }
  }

  if ((flags & GPIO_ROTATARY_ENC_FLAG) != 0U) {
    gui_hardware_test_encoder_update(encoder_delta);
  }
}

void gui_hardware_test_create(lv_obj_t *screen, lv_obj_t *home) {
  lv_obj_set_clickable(screen, true);

  lv_obj_t *back = lv_button_create(screen);
  lv_obj_set_event_bubble(back, true);
  lv_obj_set_size(back, 40, 40);
  lv_obj_set_pos(back, 8, 8);
  lv_obj_t *back_label = lv_label_create(back);
  lv_label_set_text(back_label, LV_SYMBOL_LEFT);
  lv_obj_center(back_label);
  lv_obj_add_event_cb(back, gui_hardware_test_back, LV_EVENT_CLICKED, home);

  lv_obj_t *title = lv_label_create(screen);
  lv_label_set_text(title, "Hardware Test");
  lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 20);

  lv_obj_t *touch_name = lv_label_create(screen);
  lv_label_set_text_static(touch_name, "Touch");
  lv_obj_set_pos(touch_name, 12, 65);

  lv_obj_t *touch_coordinate = lv_label_create(screen);
  lv_label_set_text_static(touch_coordinate, "X: -- Y: --");
  lv_obj_align(touch_coordinate, LV_ALIGN_TOP_RIGHT, -12, 65);
  lv_obj_add_event_cb(screen, gui_hardware_test_touch_update, LV_EVENT_PRESSED,
                      touch_coordinate);
  lv_obj_add_event_cb(screen, gui_hardware_test_touch_update,
                      LV_EVENT_PRESSING, touch_coordinate);
  lv_obj_add_event_cb(screen, gui_hardware_test_touch_update,
                      LV_EVENT_RELEASED, touch_coordinate);

  for (size_t i = 0; i < sizeof(button_pins) / sizeof(button_pins[0]); ++i) {
    int32_t y = 105 + (int32_t)i * 24;
    lv_obj_t *name = lv_label_create(screen);
    lv_label_set_text(name, button_names[i]);
    lv_obj_set_pos(name, 12, y);

    button_status[i] = lv_label_create(screen);
    lv_label_set_text_static(button_status[i], "Waiting");
    lv_obj_set_pos(button_status[i], 155, y);
    button_timers[i] = lv_timer_create(gui_hardware_test_button_timeout,
                                       BUTTON_STATUS_MS, button_status[i]);
    lv_timer_pause(button_timers[i]);
  }

  lv_obj_t *encoder_name = lv_label_create(screen);
  lv_label_set_text_static(encoder_name, "E11 encoder");
  lv_obj_set_pos(encoder_name, 12, 205);

  encoder_status = lv_label_create(screen);
  lv_label_set_text_fmt(encoder_status, "%d / %d", (int)encoder_value,
                        ENCODER_VALUE_MAX);
  lv_obj_set_pos(encoder_status, 155, 205);
  gpio_rotatary_enc_snapshot();

  lv_obj_t *status = lv_label_create(screen);
  lv_label_set_text(status, "Choose a touch button");
  lv_obj_align(status, LV_ALIGN_TOP_MID, 0, 229);

  lv_obj_t *left = lv_button_create(screen);
  lv_obj_set_event_bubble(left, true);
  lv_obj_set_size(left, 80, 45);
  lv_obj_set_pos(left, 30, 257);
  lv_obj_t *left_label = lv_label_create(left);
  lv_label_set_text(left_label, "Left");
  lv_obj_center(left_label);
  lv_obj_add_event_cb(left, gui_hardware_test_clicked, LV_EVENT_CLICKED,
                      status);

  lv_obj_t *right = lv_button_create(screen);
  lv_obj_set_event_bubble(right, true);
  lv_obj_set_size(right, 80, 45);
  lv_obj_set_pos(right, 130, 257);
  lv_obj_t *right_label = lv_label_create(right);
  lv_label_set_text(right_label, "Right");
  lv_obj_center(right_label);
  lv_obj_add_event_cb(right, gui_hardware_test_clicked, LV_EVENT_CLICKED,
                      status);
}
