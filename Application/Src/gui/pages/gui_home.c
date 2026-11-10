#include "gui/pages/gui_home.h"
#include "main.h"

static lv_obj_t *mode_label;
static lv_timer_t *mode_timer;
static bool navigation_mode;

static void gui_home_mode_timeout(lv_timer_t *timer) {
  lv_label_set_text_static(mode_label, navigation_mode ? "Mode: UI navigation"
                                                      : "Mode: Music controls");
  lv_timer_pause(timer);
}

void gui_home_set_navigation_mode(bool enabled) {
  navigation_mode = enabled;
  lv_label_set_text_static(mode_label, enabled ? "UI navigation enabled"
                                              : "Music controls enabled");
  lv_timer_reset(mode_timer);
  lv_timer_resume(mode_timer);
}

static void gui_home_open_page(lv_event_t *event) {
  lv_screen_load(lv_event_get_user_data(event));
}

void gui_home_create(lv_obj_t *screen, lv_obj_t *hardware_test,
                     lv_obj_t *firmware, lv_obj_t *esp32_test,
                     lv_obj_t *sd_info, lv_obj_t *music, lv_obj_t *touch_test) {
  lv_obj_set_scroll_dir(screen, LV_DIR_VER);

  lv_obj_t *title = lv_label_create(screen);
  lv_label_set_text(title, "Cool Music Player");
  lv_obj_set_pos(title, 8, 8);

  mode_label = lv_label_create(screen);
  lv_label_set_text_static(mode_label, "Mode: Music controls");
  lv_obj_set_pos(mode_label, 8, 30);
  lv_obj_t *hint = lv_label_create(screen);
  lv_label_set_text_static(hint, "Hold Speed 2s to switch");
  lv_obj_set_pos(hint, 8, 50);
  mode_timer = lv_timer_create(gui_home_mode_timeout, 2000U, NULL);
  if (mode_timer == NULL) {
    Error_Handler();
  }
  lv_timer_pause(mode_timer);

  lv_obj_t *music_button = lv_button_create(screen);
  lv_obj_set_size(music_button, 220, 40);
  lv_obj_set_pos(music_button, 10, 74);
  lv_obj_t *music_label = lv_label_create(music_button);
  lv_label_set_text(music_label, "Music Player");
  lv_obj_center(music_label);
  lv_obj_add_event_cb(music_button, gui_home_open_page, LV_EVENT_CLICKED,
                      music);

  lv_obj_t *sd_button = lv_button_create(screen);
  lv_obj_set_size(sd_button, 220, 40);
  lv_obj_set_pos(sd_button, 10, 118);
  lv_obj_t *sd_label = lv_label_create(sd_button);
  lv_label_set_text(sd_label, "SD Info");
  lv_obj_center(sd_label);
  lv_obj_add_event_cb(sd_button, gui_home_open_page, LV_EVENT_CLICKED, sd_info);

  lv_obj_t *button = lv_button_create(screen);
  lv_obj_set_size(button, 220, 40);
  lv_obj_set_pos(button, 10, 162);
  lv_obj_t *label = lv_label_create(button);
  lv_label_set_text(label, "Hardware Test");
  lv_obj_center(label);
  lv_obj_add_event_cb(button, gui_home_open_page, LV_EVENT_CLICKED,
                      hardware_test);

  lv_obj_t *firmware_button = lv_button_create(screen);
  lv_obj_set_size(firmware_button, 220, 40);
  lv_obj_set_pos(firmware_button, 10, 206);
  lv_obj_t *firmware_label = lv_label_create(firmware_button);
  lv_label_set_text(firmware_label, "STM32 Info");
  lv_obj_center(firmware_label);
  lv_obj_add_event_cb(firmware_button, gui_home_open_page, LV_EVENT_CLICKED,
                      firmware);

  lv_obj_t *esp32_button = lv_button_create(screen);
  lv_obj_set_size(esp32_button, 220, 40);
  lv_obj_set_pos(esp32_button, 10, 250);
  lv_obj_t *esp32_label = lv_label_create(esp32_button);
  lv_label_set_text(esp32_label, "ESP32 Test");
  lv_obj_center(esp32_label);
  lv_obj_add_event_cb(esp32_button, gui_home_open_page, LV_EVENT_CLICKED,
                      esp32_test);

  lv_obj_t *touch_button = lv_button_create(screen);
  lv_obj_set_size(touch_button, 220, 40);
  lv_obj_set_pos(touch_button, 10, 294);
  lv_obj_t *touch_label = lv_label_create(touch_button);
  lv_label_set_text_static(touch_label, "Touch Coordinate Test");
  lv_obj_center(touch_label);
  lv_obj_add_event_cb(touch_button, gui_home_open_page, LV_EVENT_CLICKED,
                      touch_test);
}
