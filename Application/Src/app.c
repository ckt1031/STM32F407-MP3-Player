#include "app.h"
#include "lcd.h"
#include "minimp3.h"
#include "stdio.h"
#include "stm32f4xx_hal.h"

extern mp3dec_t mp3d_decoder;
extern TIM_HandleTypeDef htim4;

void app_run(void) {
  // All application LVGL calls run in this task.
  lcd_lvgl_init();
  for (;;) {
    lcd_lvgl_loop();
  }
}

void initialize_app(void) {
  // Initialize MP3 encoder
  mp3dec_init(&mp3d_decoder);
  printf("MP3 decoder initialized.\r\n");

  // Initialize the rotary encoder
  HAL_TIM_Encoder_Start(&htim4, TIM_CHANNEL_ALL);
}
