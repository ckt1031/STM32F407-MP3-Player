#include "screen.h"

#include <stdio.h>
#include <string.h>

#include "lcd.h"
#include "lvgl.h"
#include "main.h"
#include "storage.h"

#define TEXT_LIMIT 500

static char text_buffer[TEXT_LIMIT + 1];
static lv_obj_t *volume_label;
static lv_obj_t *playback_label;
static lv_obj_t *speed_label;

void screen_set_volume(uint8_t volume_percent) {
  char label_text[16];
  snprintf(label_text, sizeof(label_text), "Volume: %u%%",
           (unsigned int)volume_percent);
  lv_label_set_text(volume_label, label_text);
}

void screen_set_playback_paused(bool paused) {
  lv_label_set_text(playback_label,
                    paused ? "Playback: Paused" : "Playback: Playing");
}

void screen_set_playback_speed(uint8_t speed_percent) {
  char label_text[16];
  /* Integer formatting avoids requiring floating-point printf support. */
  snprintf(label_text, sizeof(label_text), "Speed: %u.%ux",
           (unsigned int)(speed_percent / 100U),
           (unsigned int)((speed_percent % 100U) / 10U));
  lv_label_set_text(speed_label, label_text);
}

void screen_init(uint8_t volume_percent, uint8_t speed_percent) {
  /* Follow LVGL's porting order after CubeMX initializes the peripherals. */
  lv_init();
  /* STM32 HAL_GetTick supplies LVGL's millisecond tick. */
  lv_tick_set_cb(HAL_GetTick);
  lcd_init();

  lv_obj_t *screen = lv_screen_active();
  lv_obj_set_style_pad_all(screen, 8, 0);
  volume_label = lv_label_create(screen);
  lv_obj_align(volume_label, LV_ALIGN_TOP_LEFT, 0, 0);
  screen_set_volume(volume_percent);

  playback_label = lv_label_create(screen);
  lv_obj_align(playback_label, LV_ALIGN_TOP_LEFT, 0, 24);
  screen_set_playback_paused(false);

  speed_label = lv_label_create(screen);
  lv_obj_align(speed_label, LV_ALIGN_TOP_LEFT, 0, 48);
  screen_set_playback_speed(speed_percent);

  lv_obj_t *label = lv_label_create(screen);
  lv_obj_set_width(label, lv_pct(100));
  lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_align(label, LV_ALIGN_TOP_LEFT, 0, 72);
  storage_load_test_text(text_buffer, sizeof(text_buffer));
  lv_label_set_text_static(label, text_buffer);
  if (strcmp(text_buffer, "Please plug SD card") == 0) {
    lv_obj_set_style_text_color(label, lv_color_hex(0xFF0000), LV_PART_MAIN);
  }
}

void screen_process(void) { lv_timer_handler(); }
