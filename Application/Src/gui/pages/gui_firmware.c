#include "gui/pages/gui_firmware.h"

#include "FreeRTOS.h"
#include "cmsis_os2.h"
#include "stm32f4xx_hal.h"
#include "task.h"

static void gui_firmware_back(lv_event_t *event) {
  lv_screen_load(lv_event_get_user_data(event));
}

static void gui_firmware_reboot(lv_event_t *event) {
  (void)event;
  NVIC_SystemReset();
}

static void gui_firmware_update(lv_obj_t *values) {
  uint32_t hal_version = HAL_GetHalVersion();
  uint32_t seconds = osKernelGetTickCount() / osKernelGetTickFreq();
  size_t rtos_used = configTOTAL_HEAP_SIZE - xPortGetFreeHeapSize();
  lv_mem_monitor_t lvgl_memory;
  lv_mem_monitor(&lvgl_memory);
  lv_label_set_text_fmt(values,
                        "%lu MHz\n0x%03lX\n0x%04lX\n%lu.%lu.%lu\n%s\n%d.%d.%d\n"
                        "%s\n%lu:%02lu:%02lu\n%lu/%lu KiB\n%lu/%lu KiB",
                        (unsigned long)(SystemCoreClock / 1000000U),
                        (unsigned long)HAL_GetDEVID(),
                        (unsigned long)HAL_GetREVID(),
                        (unsigned long)((hal_version >> 24) & 0xffU),
                        (unsigned long)((hal_version >> 16) & 0xffU),
                        (unsigned long)((hal_version >> 8) & 0xffU),
                        tskKERNEL_VERSION_NUMBER, LVGL_VERSION_MAJOR,
                        LVGL_VERSION_MINOR, LVGL_VERSION_PATCH,
                        __FPU_USED ? "Enabled" : "Disabled",
                        (unsigned long)(seconds / 3600U),
                        (unsigned long)((seconds / 60U) % 60U),
                        (unsigned long)(seconds % 60U),
                        (unsigned long)(rtos_used / 1024U),
                        (unsigned long)(configTOTAL_HEAP_SIZE / 1024U),
                        (unsigned long)((lvgl_memory.total_size -
                                         lvgl_memory.free_size) / 1024U),
                        (unsigned long)(lvgl_memory.total_size / 1024U));
}

static void gui_firmware_timer(lv_timer_t *timer) {
  gui_firmware_update(lv_timer_get_user_data(timer));
}

void gui_firmware_create(lv_obj_t *screen, lv_obj_t *home) {
  lv_obj_t *back = lv_button_create(screen);
  lv_obj_set_size(back, 52, 44);
  lv_obj_set_pos(back, 8, 8);
  lv_obj_t *back_label = lv_label_create(back);
  lv_label_set_text(back_label, LV_SYMBOL_LEFT);
  lv_obj_center(back_label);
  lv_obj_add_event_cb(back, gui_firmware_back, LV_EVENT_CLICKED, home);

  lv_obj_t *title = lv_label_create(screen);
  lv_label_set_text(title, "STM32 Info");
  lv_obj_align(title, LV_ALIGN_TOP_RIGHT, -12, 20);

  lv_obj_t *table = lv_obj_create(screen);
  lv_obj_remove_style_all(table);
  lv_obj_set_size(table, 224, 200);
  lv_obj_set_pos(table, 8, 60);
  lv_obj_set_scroll_dir(table, LV_DIR_VER);
  lv_obj_set_style_bg_color(table, lv_palette_main(LV_PALETTE_GREY),
                            LV_PART_SCROLLBAR);
  lv_obj_set_style_bg_opa(table, LV_OPA_50, LV_PART_SCROLLBAR);
  lv_obj_set_style_width(table, 4, LV_PART_SCROLLBAR);
  lv_obj_set_style_radius(table, LV_RADIUS_CIRCLE, LV_PART_SCROLLBAR);

  lv_obj_t *names = lv_label_create(table);
  lv_obj_set_pos(names, 4, 5);
  lv_label_set_text(names, "CPU clock\nDevice ID\nRevision ID\nSTM32 HAL\n"
                           "FreeRTOS\nLVGL\nFPU\nUptime\nRTOS heap\nLVGL heap");
  lv_obj_set_style_text_line_space(names, 7, 0);

  lv_obj_t *values = lv_label_create(table);
  lv_obj_set_pos(values, 110, 5);
  lv_obj_set_width(values, 110);
  lv_obj_set_style_text_align(values, LV_TEXT_ALIGN_RIGHT, 0);
  lv_obj_set_style_text_line_space(values, 7, 0);
  gui_firmware_update(values);
  lv_timer_create(gui_firmware_timer, 1000, values);

  lv_obj_t *reboot = lv_button_create(screen);
  lv_obj_set_size(reboot, 160, 40);
  lv_obj_align(reboot, LV_ALIGN_BOTTOM_MID, 0, -12);
  lv_obj_t *reboot_label = lv_label_create(reboot);
  lv_label_set_text(reboot_label, "Reboot STM32");
  lv_obj_center(reboot_label);
  lv_obj_add_event_cb(reboot, gui_firmware_reboot, LV_EVENT_CLICKED, NULL);
}
