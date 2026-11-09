#ifndef GUI_MUSIC_H
#define GUI_MUSIC_H

#include "lvgl.h"

void gui_music_create(lv_obj_t *screen, lv_obj_t *home);
void gui_music_ready(void);
void gui_music_handle_input(uint32_t flags, int32_t encoder_delta);

#endif
