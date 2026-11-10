#ifndef GUI_ENCODER_H
#define GUI_ENCODER_H

#include <stdbool.h>
#include <stdint.h>

/* All functions and the LVGL objects they manage belong to the UI task. */
void gui_encoder_init(void);
void gui_encoder_refresh_controls(bool navigation_mode);
void gui_encoder_rotate(int32_t counter_delta);
void gui_encoder_select(void);

#endif
