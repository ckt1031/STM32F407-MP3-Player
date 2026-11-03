#include "gui_pages.h"

static void gui_hardware_test_back(lv_event_t *event) {
  lv_screen_load(lv_event_get_user_data(event));
}

static void gui_hardware_test_clicked(lv_event_t *event) {
  lv_obj_t *status = lv_event_get_user_data(event);
  lv_obj_t *button = lv_event_get_target(event);
  lv_obj_t *label = lv_obj_get_child(button, 0);
  lv_label_set_text(status, lv_label_get_text(label));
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

  lv_obj_t *status = lv_label_create(screen);
  lv_label_set_text(status, "Choose a button");
  lv_obj_align(status, LV_ALIGN_CENTER, 0, -65);

  lv_obj_t *left = lv_button_create(screen);
  lv_obj_set_size(left, 80, 50);
  lv_obj_align(left, LV_ALIGN_CENTER, -45, 0);
  lv_obj_t *left_label = lv_label_create(left);
  lv_label_set_text(left_label, "Left");
  lv_obj_center(left_label);
  lv_obj_add_event_cb(left, gui_hardware_test_clicked, LV_EVENT_CLICKED,
                      status);

  lv_obj_t *right = lv_button_create(screen);
  lv_obj_set_size(right, 80, 50);
  lv_obj_align(right, LV_ALIGN_CENTER, 45, 0);
  lv_obj_t *right_label = lv_label_create(right);
  lv_label_set_text(right_label, "Right");
  lv_obj_center(right_label);
  lv_obj_add_event_cb(right, gui_hardware_test_clicked, LV_EVENT_CLICKED,
                      status);
}
