#ifndef LCD_H
#define LCD_H

/* Call once from the application task; requires SPI1 TX DMA. */
void lcd_lvgl_init(void);
/* Run repeatedly from the same task. */
void lcd_lvgl_loop(void);

#endif
