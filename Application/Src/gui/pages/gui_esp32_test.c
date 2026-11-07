#include "gui/pages/gui_esp32_test.h"

#include "ble/ble_event.h"
#include "ble/ble_link.h"

static lv_obj_t *status_button;
static lv_obj_t *status_label;
static lv_timer_t *status_timer;

static void gui_esp32_test_status_poll(lv_timer_t *timer) {
  char response[BLE_LINK_STATUS_SIZE];
  if (ble_link_take_status(response)) {
    lv_label_set_text(status_label, response);
    lv_obj_remove_state(status_button, LV_STATE_DISABLED);
    lv_timer_pause(timer);
  }
}

static void gui_esp32_test_status_clicked(lv_event_t *event) {
  (void)event;
  if (!ble_link_request_status()) {
    lv_label_set_text(status_label, "ESP32 link unavailable");
    return;
  }
  lv_label_set_text(status_label, "Waiting for status...");
  lv_obj_add_state(status_button, LV_STATE_DISABLED);
  lv_timer_resume(status_timer);
}

static void gui_esp32_test_back(lv_event_t *event) {
  lv_screen_load(lv_event_get_user_data(event));
}

static void gui_esp32_test_led_changed(lv_event_t *event) {
  lv_obj_t *toggle = lv_event_get_target(event);
  ble_event_request_led(lv_obj_has_state(toggle, LV_STATE_CHECKED));
}

void gui_esp32_test_create(lv_obj_t *screen, lv_obj_t *home) {
  lv_obj_t *back = lv_button_create(screen);
  lv_obj_set_size(back, 40, 40);
  lv_obj_set_pos(back, 8, 8);
  lv_obj_t *back_label = lv_label_create(back);
  lv_label_set_text(back_label, LV_SYMBOL_LEFT);
  lv_obj_center(back_label);
  lv_obj_add_event_cb(back, gui_esp32_test_back, LV_EVENT_CLICKED, home);

  lv_obj_t *title = lv_label_create(screen);
  lv_label_set_text(title, "ESP32 UART Test");
  lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 20);

  lv_obj_t *heading = lv_label_create(screen);
  lv_label_set_text(heading, "ESP32 LED");
  lv_obj_set_pos(heading, 12, 70);

  lv_obj_t *toggle = lv_switch_create(screen);
  lv_obj_set_size(toggle, 44, 25);
  lv_obj_set_pos(toggle, 174, 67);
  lv_obj_add_event_cb(toggle, gui_esp32_test_led_changed,
                      LV_EVENT_VALUE_CHANGED, NULL);

  status_button = lv_button_create(screen);
  lv_obj_set_size(status_button, 216, 40);
  lv_obj_set_pos(status_button, 12, 112);
  lv_obj_t *status_button_label = lv_label_create(status_button);
  lv_label_set_text(status_button_label, "SYSTEM_STATUS");
  lv_obj_center(status_button_label);
  lv_obj_add_event_cb(status_button, gui_esp32_test_status_clicked,
                      LV_EVENT_CLICKED, NULL);

  status_label = lv_label_create(screen);
  lv_obj_set_width(status_label, 216);
  lv_obj_set_pos(status_label, 12, 166);
  lv_label_set_text(status_label, "Status test not run");

  status_timer = lv_timer_create(gui_esp32_test_status_poll, 100, NULL);
  lv_timer_pause(status_timer);
}
