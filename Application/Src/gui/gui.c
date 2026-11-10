#include "gui/gui.h"
#include "gui/gui_encoder.h"
#include "gui/gui_mode_notice.h"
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

#define GUI_INPUT_FLAGS                                                        \
  (GPIO_BUTTONS_FLAGS | GPIO_BUTTON_SPEED_HOLD | GPIO_ROTATARY_ENC_FLAG |      \
   STORAGE_READY_FLAG |                                                       \
   STORAGE_INFO_READY_FLAG)

lv_obj_t *hardware_test;

static lv_obj_t *encoder_screen;
static lv_obj_t *home_screen;
static bool navigation_mode;
static bool speed_hold_on_home;

static void gui_refresh_controls(void) {
  encoder_screen = lv_screen_active();
  gui_encoder_refresh_controls(navigation_mode);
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
  gui_mode_notice_init();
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
    gui_refresh_controls();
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
      gui_refresh_controls();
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
      gui_mode_notice_show(navigation_mode);
      gui_refresh_controls();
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
