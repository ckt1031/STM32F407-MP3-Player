#ifndef APP_SCREEN_H
#define APP_SCREEN_H

#include <stdint.h>

void screen_init(uint8_t volume_percent);
void screen_set_volume(uint8_t volume_percent);
void screen_process(void);

#endif
