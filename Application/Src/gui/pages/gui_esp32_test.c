#include "gui/pages/gui_esp32_test.h"

#include "gui/gui_page.h"
#include "ble/ble_event.h"

static void gui_esp32_test_led_changed(lv_event_t *event) {
  lv_obj_t *toggle = lv_event_get_target(event);
  ble_event_request_led(lv_obj_has_state(toggle, LV_STATE_CHECKED));
}

void gui_esp32_test_create(lv_obj_t *screen, lv_obj_t *home) {
  gui_page_create_header(screen, home, "ESP32 Test");

  lv_obj_t *heading = lv_label_create(screen);
  lv_label_set_text(heading, "ESP32 LED");
  lv_obj_set_pos(heading, 12, 70);

  lv_obj_t *toggle = lv_switch_create(screen);
  lv_obj_set_size(toggle, 44, 25);
  lv_obj_set_pos(toggle, 174, 67);
  lv_obj_add_event_cb(toggle, gui_esp32_test_led_changed,
                      LV_EVENT_VALUE_CHANGED, NULL);

}
