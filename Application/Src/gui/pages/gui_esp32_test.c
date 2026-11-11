#include "gui/pages/gui_esp32_test.h"

#include "ble/ble_event.h"

static void gui_esp32_test_back(lv_event_t *event) {
  lv_screen_load(lv_event_get_user_data(event));
}

static void gui_esp32_test_led_changed(lv_event_t *event) {
  lv_obj_t *toggle = lv_event_get_target(event);
  ble_event_request_led(lv_obj_has_state(toggle, LV_STATE_CHECKED));
}

void gui_esp32_test_create(lv_obj_t *screen, lv_obj_t *home) {
  lv_obj_t *back = lv_button_create(screen);
  lv_obj_set_size(back, 52, 44);
  lv_obj_set_pos(back, 8, 8);
  lv_obj_t *back_label = lv_label_create(back);
  lv_label_set_text(back_label, LV_SYMBOL_LEFT);
  lv_obj_center(back_label);
  lv_obj_add_event_cb(back, gui_esp32_test_back, LV_EVENT_CLICKED, home);

  lv_obj_t *title = lv_label_create(screen);
  lv_label_set_text(title, "ESP32 Test");
  lv_obj_align(title, LV_ALIGN_TOP_RIGHT, -12, 20);

  lv_obj_t *heading = lv_label_create(screen);
  lv_label_set_text(heading, "ESP32 LED");
  lv_obj_set_pos(heading, 12, 70);

  lv_obj_t *toggle = lv_switch_create(screen);
  lv_obj_set_size(toggle, 44, 25);
  lv_obj_set_pos(toggle, 174, 67);
  lv_obj_add_event_cb(toggle, gui_esp32_test_led_changed,
                      LV_EVENT_VALUE_CHANGED, NULL);

}
