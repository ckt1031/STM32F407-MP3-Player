#ifndef APP_AUDIO_H
#define APP_AUDIO_H

#include <stdbool.h>
#include <stdint.h>

void audio_init(void);
bool audio_toggle_pause(void);
bool audio_adjust_volume(int32_t detents);
uint8_t audio_get_volume(void);
void audio_check_error(void);

#endif
