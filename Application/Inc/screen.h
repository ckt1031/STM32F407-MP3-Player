#ifndef APP_SCREEN_H
#define APP_SCREEN_H

#include <stdbool.h>
#include <stdint.h>

void screen_init(uint8_t volume_percent, uint8_t speed_percent);
void screen_set_playback_paused(bool paused);
void screen_set_playback_speed(uint8_t speed_percent);
void screen_set_volume(uint8_t volume_percent);
void screen_process(void);

#endif
