#include "gui_firmware.h"

#include "FreeRTOS.h"
#include "cmsis_os2.h"
#include "stm32f4xx_hal.h"
#include "task.h"

static void gui_firmware_back(lv_event_t *event) {
  lv_screen_load(lv_event_get_user_data(event));
}

static void gui_firmware_update(lv_obj_t *values) {
  uint32_t hal_version = HAL_GetHalVersion();
  uint32_t seconds = osKernelGetTickCount() / osKernelGetTickFreq();
  lv_label_set_text_fmt(values,
                        "%lu MHz\n\n%lu.%lu.%lu\n\n%s\n\n%d.%d.%d\n\n"
                        "%s\n\n%lu:%02lu:%02lu",
                        (unsigned long)(SystemCoreClock / 1000000U),
                        (unsigned long)((hal_version >> 24) & 0xffU),
                        (unsigned long)((hal_version >> 16) & 0xffU),
                        (unsigned long)((hal_version >> 8) & 0xffU),
                        tskKERNEL_VERSION_NUMBER, LVGL_VERSION_MAJOR,
                        LVGL_VERSION_MINOR, LVGL_VERSION_PATCH,
                        __FPU_USED ? "Enabled" : "Disabled",
                        (unsigned long)(seconds / 3600U),
                        (unsigned long)((seconds / 60U) % 60U),
                        (unsigned long)(seconds % 60U));
}

static void gui_firmware_timer(lv_timer_t *timer) {
  gui_firmware_update(lv_timer_get_user_data(timer));
}

void gui_firmware_create(lv_obj_t *screen, lv_obj_t *home) {
  lv_obj_t *back = lv_button_create(screen);
  lv_obj_set_size(back, 40, 40);
  lv_obj_set_pos(back, 8, 8);
  lv_obj_t *back_label = lv_label_create(back);
  lv_label_set_text(back_label, LV_SYMBOL_LEFT);
  lv_obj_center(back_label);
  lv_obj_add_event_cb(back, gui_firmware_back, LV_EVENT_CLICKED, home);

  lv_obj_t *title = lv_label_create(screen);
  lv_label_set_text(title, "Firmware Info");
  lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 20);

  lv_obj_t *names = lv_label_create(screen);
  lv_obj_set_pos(names, 12, 65);
  lv_label_set_text(names, "CPU clock\n\nSTM32 HAL\n\nFreeRTOS\n\n"
                           "LVGL\n\nFPU\n\nUptime");

  lv_obj_t *values = lv_label_create(screen);
  lv_obj_set_pos(values, 118, 65);
  lv_obj_set_width(values, 110);
  lv_obj_set_style_text_align(values, LV_TEXT_ALIGN_RIGHT, 0);
  gui_firmware_update(values);
  lv_timer_create(gui_firmware_timer, 1000, values);
}
