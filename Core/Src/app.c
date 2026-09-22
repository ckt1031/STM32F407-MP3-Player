#include "app.h"

#include <stdio.h>

#include "lcd.h"
#include "lvgl.h"
#include "main.h"

void app_init(void) {
  /* Follow LVGL's porting order after CubeMX initializes the peripherals.
   * https://lvgl.io/docs/open/getting_started/porting */
  lv_init();
  /* STM32 HAL_GetTick supplies the millisecond tick LVGL needs for delays
   * and timers. See https://lvgl.io/docs/open/integration/overview */
  lv_tick_set_cb(HAL_GetTick);
  lcd_init();

  lv_obj_t *label = lv_label_create(lv_screen_active());
  lv_label_set_text(label, "Hello STM32!");
  lv_obj_center(label);

  printf("Hello STM32!\r\n");
  printf("__FPU_PRESENT = %d\r\n", __FPU_PRESENT);
}

void app_process(void) {
  /* Run LVGL's timers and display refresh in the main loop. The porting guide
   * uses the same 5 ms pause: https://lvgl.io/docs/open/getting_started/porting
   */
  lv_timer_handler();
  HAL_Delay(5);
}
