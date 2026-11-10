#include "gui/gui.h"
#include "gui/pages/gui_esp32_test.h"
#include "gui/pages/gui_firmware.h"
#include "gui/pages/gui_hardware_test.h"
#include "gui/pages/gui_home.h"
#include "gui/pages/gui_music.h"
#include "gui/pages/gui_sd_info.h"
#include "gui/pages/gui_touch_test.h"

#include "cmsis_os2.h"
#include "gpio/gpio_buttons.h"
#include "gpio/gpio_rotatary_enc.h"
#include "lcd.h"
#include "lvgl.h"
#include "main.h"
#include "stm32f4xx_hal.h"
#include "storage.h"
#include <lvgl/lv_types.h>

#define GUI_INPUT_FLAGS                                                        \
  (GPIO_BUTTONS_FLAGS | GPIO_BUTTON_SPEED_HOLD | GPIO_ROTATARY_ENC_FLAG |      \
   STORAGE_READY_FLAG |                                                       \
   STORAGE_INFO_READY_FLAG)

lv_obj_t *hardware_test;

static lv_group_t *encoder_group;
static lv_indev_t *encoder_input;
static lv_obj_t *encoder_screen;
static lv_obj_t *home_screen;
static lv_style_t navigation_outline;
static lv_style_t editing_outline;
static int32_t encoder_partial_counts;
static int16_t pending_detents;
static bool select_pressed;
static bool navigation_mode;
static bool speed_hold_on_home;

static void gui_encoder_read(lv_indev_t *indev, lv_indev_data_t *data) {
  (void)indev;
  data->key = LV_KEY_ENTER;
  data->state = select_pressed ? LV_INDEV_STATE_PRESSED
                               : LV_INDEV_STATE_RELEASED;
  data->enc_diff = pending_detents;
  pending_detents = 0;
}

static void gui_encoder_add_controls(lv_obj_t *parent) {
  uint32_t count = lv_obj_get_child_count(parent);
  for (uint32_t i = 0; i < count; ++i) {
    lv_obj_t *child = lv_obj_get_child(parent, (int32_t)i);
    /* Song rows are clickable labels. Skip ordinary labels and containers. */
    bool is_control = lv_obj_check_type(child, &lv_button_class) ||
                      lv_obj_check_type(child, &lv_dropdown_class) ||
                      lv_obj_check_type(child, &lv_slider_class) ||
                      lv_obj_check_type(child, &lv_switch_class) ||
                      lv_obj_check_type(child, &lv_label_class);
    if (is_control && lv_obj_is_clickable(child)) {
      lv_obj_add_style(child, &navigation_outline,
                       LV_STATE_FOCUSED | LV_STATE_FOCUS_KEY);
      lv_obj_add_style(child, &editing_outline,
                       LV_STATE_FOCUSED | LV_STATE_EDITED);
      lv_obj_set_scroll_on_focus(child, true);
      lv_group_add_obj(encoder_group, child);
    }
    gui_encoder_add_controls(child);
  }
}

static void gui_encoder_refresh_controls(void) {
  lv_group_set_editing(encoder_group, false);
  lv_group_remove_all_objs(encoder_group);
  encoder_screen = lv_screen_active();
  encoder_partial_counts = 0;
  if (navigation_mode) {
    gui_encoder_add_controls(encoder_screen);
  }
}

static void gui_encoder_rotate(int32_t counter_delta) {
  if (counter_delta == 0) {
    return;
  }
  /* Keep incomplete detents across UI wakeups. */
  pending_detents = (int16_t)gpio_rotatary_enc_adjust(
      0, counter_delta, &encoder_partial_counts, INT16_MIN, INT16_MAX);
  if (pending_detents != 0) {
    lv_indev_read(encoder_input);
  }
}

static void gui_encoder_select(void) {
  lv_obj_t *selected = lv_group_get_focused(encoder_group);
  if (selected == NULL || lv_obj_is_hidden(selected) ||
      lv_obj_has_state(selected, LV_STATE_DISABLED)) {
    return;
  }
  if (lv_obj_check_type(selected, &lv_slider_class) &&
      lv_group_get_editing(encoder_group)) {
    lv_group_set_editing(encoder_group, false);
    return;
  }

  bool open_dropdown = lv_obj_check_type(selected, &lv_dropdown_class) &&
                       !lv_group_get_editing(encoder_group);
  /* PE0 supplies a debounced press event. Send one short Enter gesture. */
  select_pressed = true;
  lv_indev_read(encoder_input);
  select_pressed = false;
  lv_indev_read(encoder_input);
  if (open_dropdown && lv_group_get_editing(encoder_group)) {
    lv_dropdown_open(selected);
  }
}

static void gui_encoder_init(void) {
  encoder_group = lv_group_create();
  encoder_input = lv_indev_create();
  if (encoder_group == NULL || encoder_input == NULL) {
    Error_Handler();
    return;
  }
  lv_group_set_wrap(encoder_group, false);
  lv_indev_set_type(encoder_input, LV_INDEV_TYPE_ENCODER);
  lv_indev_set_group(encoder_input, encoder_group);
  lv_indev_set_mode(encoder_input, LV_INDEV_MODE_EVENT);
  lv_indev_set_read_cb(encoder_input, gui_encoder_read);

  lv_style_init(&navigation_outline);
  lv_style_set_outline_width(&navigation_outline, 2);
  lv_style_set_outline_pad(&navigation_outline, -2);
  lv_style_set_outline_color(&navigation_outline,
                             lv_palette_main(LV_PALETTE_BLUE));
  lv_style_set_outline_opa(&navigation_outline, LV_OPA_COVER);
  lv_style_init(&editing_outline);
  lv_style_set_outline_color(&editing_outline,
                             lv_palette_main(LV_PALETTE_ORANGE));
}

// osDelay takes scheduler ticks, not milliseconds. Round up to avoid zero
// ticks.
static uint32_t gui_ms_to_ticks(uint32_t ms) {
  return (uint32_t)(((uint64_t)ms * osKernelGetTickFreq() + 999U) / 1000U);
}

static void gui_delay_ms(uint32_t ms) {
  if (ms > 0) {
    // Block this task so FreeRTOS can run other work during the delay.
    osDelay(gui_ms_to_ticks(ms));
  }
}

void gui_init(void) {
  lv_init();
  lv_tick_set_cb(osKernelGetTickCount);
  lv_delay_set_cb(gui_delay_ms);
  lcd_init();

  // The default theme fills buttons with the primary color, which is the stock
  // blue. Re-init it with a neutral grey so buttons stay monochrome.
  lv_theme_default_init(
      lv_display_get_default(), lv_palette_darken(LV_PALETTE_GREY, 3),
      lv_palette_main(LV_PALETTE_GREY), false, LV_FONT_DEFAULT);

  lv_obj_t *home = lv_screen_active();
  home_screen = home;
  hardware_test = lv_obj_create(NULL);
  lv_obj_t *firmware = lv_obj_create(NULL);
  lv_obj_t *esp32_test = lv_obj_create(NULL);
  lv_obj_t *sd_info = lv_obj_create(NULL);
  lv_obj_t *music = lv_obj_create(NULL);
  lv_obj_t *touch_test = lv_obj_create(NULL);
  gui_home_create(home, hardware_test, firmware, esp32_test, sd_info, music,
                  touch_test);
  gui_hardware_test_create(hardware_test, home);
  gui_firmware_create(firmware, home);
  gui_esp32_test_create(esp32_test, home);
  gui_sd_info_create(sd_info, home);
  gui_music_create(music, home);
  gui_touch_test_create(touch_test, home);
  gui_encoder_init();
}

// Keep all LVGL work in the UI task. The IRQ never creates or updates widgets.
void gui_loop(void) {
  // Process drawing/timers, then wait for hardware input or LVGL's next
  // deadline.
  uint32_t time_till_next = lv_timer_handler();
  if (lv_screen_active() != encoder_screen) {
    speed_hold_on_home = false;
    gui_encoder_refresh_controls();
  }

  uint32_t timeout_ticks;
  if (time_till_next == LV_NO_TIMER_READY) {
    timeout_ticks = osWaitForever;
  } else {
    // Zero would spin without yielding.
    if (time_till_next == 0) {
      time_till_next = 5;
    }
    timeout_ticks = gui_ms_to_ticks(time_till_next);
  }

  uint32_t flags =
      osThreadFlagsWait(GUI_INPUT_FLAGS, osFlagsWaitAny, timeout_ticks);
  if ((flags & osFlagsError) == 0U) {
    if ((flags & STORAGE_READY_FLAG) != 0U) {
      gui_music_ready();
      /* Scanning can make a different set of song rows selectable. */
      gui_encoder_refresh_controls();
    }
    if ((flags & STORAGE_INFO_READY_FLAG) != 0U) {
      gui_sd_info_ready();
    }
    int32_t encoder_delta = (flags & GPIO_ROTATARY_ENC_FLAG) != 0U
                                ? gpio_rotatary_enc_read_delta()
                                : 0;
    if ((flags & GPIO_BUTTON_SPEED) != 0U) {
      speed_hold_on_home = lv_screen_active() == home_screen;
    }
    if ((flags & GPIO_BUTTON_SPEED_HOLD) != 0U &&
        speed_hold_on_home && lv_screen_active() == home_screen) {
      speed_hold_on_home = false;
      navigation_mode = !navigation_mode;
      gui_home_set_navigation_mode(navigation_mode);
      gui_encoder_refresh_controls();
      encoder_delta = 0;
      flags &= ~(GPIO_ROTATARY_ENC_FLAG | GPIO_BUTTON_PLAY);
    }
    gui_hardware_test_handle_input(flags, encoder_delta);
    if (navigation_mode) {
      gui_music_handle_input(flags & ~(GPIO_BUTTON_PLAY | GPIO_ROTATARY_ENC_FLAG),
                             0);
      gui_encoder_rotate(encoder_delta);
      if ((flags & GPIO_BUTTON_PLAY) != 0U) {
        gui_encoder_select();
      }
    } else {
      gui_music_handle_input(flags, encoder_delta);
    }
  }
}
