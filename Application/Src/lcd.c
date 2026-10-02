#include "lcd.h"

#include "cmsis_os2.h"
#include "lvgl.h"

// Run in global main initialization function
void lcd_lvgl_init(void) {
  // Initialize the LCD display
  lv_init();
  // Set the tick callback function for LVGL
  // https://lvgl.io/docs/open/integration/chip_vendors/stm32/add_lvgl_to_your_stm32_project
  // https://lvgl.io/docs/open/integration/overview#tick-interface
  lv_tick_set_cb(osKernelGetTickCount);
}

// Run in LCD task loop (FreeRTOS task)
void lcd_lvgl_loop(void) {
  /* Periodically call the LVGL timer handler */
  uint32_t time_till_next = lv_timer_handler();

  /* Dynamic sleep based on LVGL's internal requirements */
  osDelay(time_till_next == 0 ? 1 : time_till_next);
}
