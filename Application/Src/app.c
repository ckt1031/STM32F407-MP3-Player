#include "app.h"

#include "lcd.h"
#include "minimp3.h"
#include "stdio.h"

extern mp3dec_t mp3d_decoder;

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
  printf("MP3 decoder initialized.\n");
}
