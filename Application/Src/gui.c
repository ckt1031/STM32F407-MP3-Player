#include "gui.h"

#include "cmsis_os2.h"
#include "lcd.h"
#include "lvgl.h"
#include "stm32f4xx_hal.h"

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

static void touch_button_clicked(lv_event_t *event) {
  lv_obj_t *status = lv_event_get_user_data(event);
  lv_obj_t *button = lv_event_get_target(event);
  lv_obj_t *label = lv_obj_get_child(button, 0);
  lv_label_set_text(status, lv_label_get_text(label));
}

void gui_init(void) {
  lv_init();
  lv_tick_set_cb(osKernelGetTickCount);
  lv_delay_set_cb(gui_delay_ms);
  lcd_init();

  // A label becomes font pixels in the draw buffers, not character codes on
  // SPI.
  lv_obj_t *title_label = lv_label_create(lv_scr_act());
  lv_label_set_text(title_label, "Cool Music Player");
  lv_obj_set_pos(title_label, 8, 8);

  lv_obj_t *status = lv_label_create(lv_scr_act());
  lv_label_set_text(status, "Choose a button");
  lv_obj_align(status, LV_ALIGN_CENTER, 0, -65);

  lv_obj_t *left = lv_button_create(lv_scr_act());
  lv_obj_set_size(left, 100, 70);
  lv_obj_align(left, LV_ALIGN_CENTER, -55, 0);
  lv_obj_t *left_label = lv_label_create(left);
  lv_label_set_text(left_label, "Left");
  lv_obj_center(left_label);
  lv_obj_add_event_cb(left, touch_button_clicked, LV_EVENT_CLICKED, status);

  lv_obj_t *right = lv_button_create(lv_scr_act());
  lv_obj_set_size(right, 100, 70);
  lv_obj_align(right, LV_ALIGN_CENTER, 55, 0);
  lv_obj_t *right_label = lv_label_create(right);
  lv_label_set_text(right_label, "Right");
  lv_obj_center(right_label);
  lv_obj_add_event_cb(right, touch_button_clicked, LV_EVENT_CLICKED, status);
}

// Keep all LVGL work in the UI task. The IRQ never creates or updates widgets.
void gui_loop(void) {
  // Process drawing/timers, then sleep until LVGL next needs attention.
  uint32_t time_till_next = lv_timer_handler();

  // Zero would spin without yielding. The no-timer sentinel is not a delay.
  if (time_till_next == LV_NO_TIMER_READY || time_till_next == 0) {
    time_till_next = 5;
  }
  gui_delay_ms(time_till_next);
}
