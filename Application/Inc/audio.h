#ifndef APP_AUDIO_H
#define APP_AUDIO_H

#include <stdbool.h>
#include <stdint.h>

void audio_init(void);
bool audio_toggle_pause(void);
/* Speed is a percentage: 50, 100, 150, or 200. */
uint8_t audio_toggle_speed(void);
uint8_t audio_get_speed(void);
bool audio_adjust_volume(int32_t detents);
uint8_t audio_get_volume(void);
void audio_check_error(void);

#endif
