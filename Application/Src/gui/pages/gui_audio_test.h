#ifndef GUI_AUDIO_TEST_H
#define GUI_AUDIO_TEST_H

#include "lvgl.h"

void gui_audio_test_create(lv_obj_t *screen, lv_obj_t *home);
/* Handle physical button flags in the UI task. */
void gui_audio_test_handle_input(uint32_t flags, int32_t encoder_delta);

#endif
