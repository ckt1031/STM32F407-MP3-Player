#ifndef LCD_H
#define LCD_H

#include <stdbool.h>

/* Call once from the application task; requires SPI1 TX DMA. */
void lcd_lvgl_init(void);
/* Apply connection status from the UI task. */
void lcd_set_esp_connection_status(bool connected);
/* Run repeatedly from the same task. */
void lcd_lvgl_loop(void);

#endif
