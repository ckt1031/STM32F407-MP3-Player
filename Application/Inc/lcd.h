#ifndef LCD_H
#define LCD_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
  uint16_t raw_x;
  uint16_t raw_y;
  uint16_t filtered_x;
  uint16_t filtered_y;
  int32_t x;
  int32_t y;
  bool sampled;
  bool pressed;
  bool irq_active;
} lcd_touch_sample_t;


/* Call once in the UI task after LVGL and its timing callbacks are set up. */
void lcd_init(void);

/* UI task only. Returns the latest reading; coordinates persist on release. */
lcd_touch_sample_t lcd_touch_get_sample(void);

#endif
