#include "gui/gui_mode_notice.h"

#include "lvgl.h"
#include "main.h"

#define MODE_MESSAGE_MS 4000U
#define MODE_BLUR_RADIUS 8

static lv_obj_t *mode_message;
static lv_timer_t *mode_timer;

static void gui_mode_notice_timeout(lv_timer_t *timer) {
  lv_msgbox_close(mode_message);
  mode_message = NULL;
  lv_obj_set_style_blur_radius(lv_layer_top(), 0, 0);
  lv_obj_set_style_blur_backdrop(lv_layer_top(), false, 0);
  lv_timer_pause(timer);
}

void gui_mode_notice_show(bool enabled) {
  if (mode_message != NULL) {
    lv_msgbox_close(mode_message);
  }
  mode_message = lv_msgbox_create(lv_layer_top());
  if (mode_message == NULL) {
    Error_Handler();
    return;
  }
  lv_obj_set_style_blur_backdrop(lv_layer_top(), true, 0);
  lv_obj_set_style_blur_radius(lv_layer_top(), MODE_BLUR_RADIUS, 0);
  lv_obj_set_width(mode_message, 210);
  lv_msgbox_add_title(mode_message, "Control mode");
  lv_msgbox_add_text(mode_message, enabled ? "UI navigation enabled"
                                           : "Music controls enabled");
  lv_timer_reset(mode_timer);
  lv_timer_resume(mode_timer);
}

void gui_mode_notice_init(void) {
  mode_timer = lv_timer_create(gui_mode_notice_timeout, MODE_MESSAGE_MS, NULL);
  if (mode_timer == NULL) {
    Error_Handler();
    return;
  }
  lv_timer_pause(mode_timer);
}
