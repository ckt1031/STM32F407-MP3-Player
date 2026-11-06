#include "gui_hardware_test.h"

#include "cmsis_os2.h"
#include "gpio/gpio_buttons.h"
#include "gpio/gpio_rotatary_enc.h"

#define HARDWARE_FLAGS (GPIO_BUTTONS_FLAGS | GPIO_ROTATARY_ENC_FLAG)
/* One UI step per full quadrature cycle; check against the module's detents. */
#define ENCODER_COUNTS_PER_STEP 4
#define ENCODER_VALUE_MAX 100
#define BUTTON_STATUS_MS 1000U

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

static void gui_hardware_test_encoder_update(void) {
  int32_t delta = gpio_rotatary_enc_read_delta();

  encoder_partial_counts += delta;
  int32_t value =
      encoder_value + encoder_partial_counts / ENCODER_COUNTS_PER_STEP;
  encoder_partial_counts %= ENCODER_COUNTS_PER_STEP;

  // Set limits and discard outward movement at either limit so reversal
  // responds normally.
  if (value < 0) {
    value = 0;
  } else if (value > ENCODER_VALUE_MAX) {
    value = ENCODER_VALUE_MAX;
  }

  /* Discard outward movement at either limit so reversal responds normally. */
  if ((value == 0 && encoder_partial_counts < 0) ||
      (value == ENCODER_VALUE_MAX && encoder_partial_counts > 0)) {
    encoder_partial_counts = 0;
  }

  if (value != encoder_value) {
    encoder_value = value;
    lv_label_set_text_fmt(encoder_status, "%d / %d", (int)encoder_value,
                          ENCODER_VALUE_MAX);
  }
}

static void gui_hardware_test_button_timeout(lv_timer_t *timer) {
  lv_label_set_text_static(lv_timer_get_user_data(timer), "Waiting");
  lv_timer_pause(timer);
}

static void gui_hardware_test_back(lv_event_t *event) {
  lv_screen_load(lv_event_get_user_data(event));
}

static void gui_hardware_test_clicked(lv_event_t *event) {
  lv_obj_t *status = lv_event_get_user_data(event);
  lv_obj_t *button = lv_event_get_target(event);
  lv_obj_t *label = lv_obj_get_child(button, 0);
  lv_label_set_text(status, lv_label_get_text(label));
}

void gui_hardware_test_wait(uint32_t timeout_ticks) {
  uint32_t flags =
      osThreadFlagsWait(HARDWARE_FLAGS, osFlagsWaitAny, timeout_ticks);

  if ((flags & osFlagsError) != 0U) {
    return;
  }

  for (size_t i = 0; i < sizeof(button_pins) / sizeof(button_pins[0]); ++i) {
    if ((flags & button_pins[i]) != 0U) {
      lv_label_set_text_static(button_status[i], "Pressed");
      lv_timer_reset(button_timers[i]);
      lv_timer_resume(button_timers[i]);
    }
  }

  if ((flags & GPIO_ROTATARY_ENC_FLAG) != 0U) {
    gui_hardware_test_encoder_update();
  }
}

void gui_hardware_test_create(lv_obj_t *screen, lv_obj_t *home) {
  lv_obj_t *back = lv_button_create(screen);
  lv_obj_set_size(back, 40, 40);
  lv_obj_set_pos(back, 8, 8);
  lv_obj_t *back_label = lv_label_create(back);
  lv_label_set_text(back_label, LV_SYMBOL_LEFT);
  lv_obj_center(back_label);
  lv_obj_add_event_cb(back, gui_hardware_test_back, LV_EVENT_CLICKED, home);

  lv_obj_t *title = lv_label_create(screen);
  lv_label_set_text(title, "Hardware Test");
  lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 20);

  lv_obj_t *instructions = lv_label_create(screen);
  lv_obj_set_width(instructions, 216);
  lv_label_set_text(instructions,
                    "Press buttons or turn E11.");
  lv_obj_set_pos(instructions, 12, 65);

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
  lv_obj_set_size(left, 80, 45);
  lv_obj_set_pos(left, 30, 257);
  lv_obj_t *left_label = lv_label_create(left);
  lv_label_set_text(left_label, "Left");
  lv_obj_center(left_label);
  lv_obj_add_event_cb(left, gui_hardware_test_clicked, LV_EVENT_CLICKED,
                      status);

  lv_obj_t *right = lv_button_create(screen);
  lv_obj_set_size(right, 80, 45);
  lv_obj_set_pos(right, 130, 257);
  lv_obj_t *right_label = lv_label_create(right);
  lv_label_set_text(right_label, "Right");
  lv_obj_center(right_label);
  lv_obj_add_event_cb(right, gui_hardware_test_clicked, LV_EVENT_CLICKED,
                      status);
}
