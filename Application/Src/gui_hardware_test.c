#include "gui_pages.h"

#include "cmsis_os2.h"
#include "main.h"

#define BUTTON_FLAGS                                                           \
  (BTN_PLAY_Pin | BTN_SPEED_Pin | BTN_PREV_Pin | BTN_NEXT_Pin)
#define ENCODER_FLAG (1U << 4)
#define HARDWARE_FLAGS (BUTTON_FLAGS | ENCODER_FLAG)
/* One UI step per full quadrature cycle; check against the module's detents. */
#define ENCODER_COUNTS_PER_STEP 4
#define ENCODER_VALUE_MAX 100

/* Created before the scheduler starts; UI thread flags 0-4 belong to this page.
 */
extern osThreadId_t UserInterfaceHandle;
extern TIM_HandleTypeDef htim4;

static const uint16_t button_pins[] = {BTN_PLAY_Pin, BTN_SPEED_Pin,
                                       BTN_PREV_Pin, BTN_NEXT_Pin};
static const char *const button_names[] = {"Play (PE0)", "Speed (PE1)",
                                           "Previous (PE2)", "Next (PE3)"};
static lv_obj_t *button_status[4];
/* Encoder value, partial steps, and counter snapshot belong to the UI task. */
static lv_obj_t *encoder_status;
static uint16_t encoder_previous_count;
static int32_t encoder_partial_counts;
static int32_t encoder_value;
/* Only button IRQs access this latch; all four run at NVIC priority 5. */
static uint16_t button_detected;

void HAL_GPIO_EXTI_Callback(uint16_t pin) {
  /* Each button needs only one detection until reset. */
  if ((pin & BUTTON_FLAGS) == 0U || (button_detected & pin) != 0U) {
    return;
  }

  osKernelState_t state = osKernelGetState();
  if (state != osKernelRunning && state != osKernelLocked) {
    return;
  }

  if (HAL_GPIO_ReadPin(GPIOE, pin) == GPIO_PIN_RESET) {
    button_detected |= pin;
    /* Priority 5 permits this ISR-safe call. Valid handle/bits cannot fill up.
     */
    (void)osThreadFlagsSet(UserInterfaceHandle, pin);
  }
}

void HAL_TIM_IC_CaptureCallback(TIM_HandleTypeDef *htim) {
  if (htim->Instance != TIM4) {
    return;
  }

  /* The encoder starts before the scheduler and UI thread are initialized. */
  osKernelState_t state = osKernelGetState();
  if (state != osKernelRunning && state != osKernelLocked) {
    return;
  }

  /* Priority 5 permits this ISR-safe call. The counter retains net movement
   * when multiple wakeups merge; valid handle/bits cannot fill up. */
  (void)osThreadFlagsSet(UserInterfaceHandle, ENCODER_FLAG);
}

static void gui_hardware_test_encoder_update(void) {
  uint16_t count = (uint16_t)__HAL_TIM_GET_COUNTER(&htim4);
  int32_t delta = (int32_t)count - encoder_previous_count;
  encoder_previous_count = count;

  /* TIM4 wraps at 65535. Reads must be less than 32768 net counts apart. */
  if (delta > INT16_MAX) {
    delta -= 65536;
  } else if (delta < INT16_MIN) {
    delta += 65536;
  }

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
      lv_label_set_text_static(button_status[i], "Detected");
    }
  }

  if ((flags & ENCODER_FLAG) != 0U) {
    gui_hardware_test_encoder_update();
  }
}

void gui_hardware_test_create(lv_obj_t *screen, lv_obj_t *home) {
  lv_obj_t *back = lv_button_create(screen);
  lv_obj_set_size(back, 70, 40);
  lv_obj_set_pos(back, 8, 8);
  lv_obj_t *back_label = lv_label_create(back);
  lv_label_set_text(back_label, "Back");
  lv_obj_center(back_label);
  lv_obj_add_event_cb(back, gui_hardware_test_back, LV_EVENT_CLICKED, home);

  lv_obj_t *title = lv_label_create(screen);
  lv_label_set_text(title, "Hardware Test");
  lv_obj_align(title, LV_ALIGN_TOP_RIGHT, -8, 20);

  lv_obj_t *instructions = lv_label_create(screen);
  lv_obj_set_width(instructions, 216);
  lv_label_set_text(instructions,
                    "Press buttons or turn E11.\nButton presses stay visible.");
  lv_obj_set_pos(instructions, 12, 65);

  for (size_t i = 0; i < sizeof(button_pins) / sizeof(button_pins[0]); ++i) {
    int32_t y = 105 + (int32_t)i * 24;
    lv_obj_t *name = lv_label_create(screen);
    lv_label_set_text(name, button_names[i]);
    lv_obj_set_pos(name, 12, y);

    button_status[i] = lv_label_create(screen);
    lv_label_set_text_static(button_status[i], "Waiting");
    lv_obj_set_pos(button_status[i], 155, y);
  }

  lv_obj_t *encoder_name = lv_label_create(screen);
  lv_label_set_text_static(encoder_name, "E11 encoder");
  lv_obj_set_pos(encoder_name, 12, 205);

  encoder_status = lv_label_create(screen);
  lv_label_set_text_fmt(encoder_status, "%d / %d", (int)encoder_value,
                        ENCODER_VALUE_MAX);
  lv_obj_set_pos(encoder_status, 155, 205);
  encoder_previous_count = (uint16_t)__HAL_TIM_GET_COUNTER(&htim4);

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
