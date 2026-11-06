#ifndef GUI_HARDWARE_TEST_H
#define GUI_HARDWARE_TEST_H

#include "lvgl.h"

/* Create page content in the UI task; screens remain owned by LVGL. */
void gui_hardware_test_create(lv_obj_t *screen, lv_obj_t *home);
/* Update the test values from input flags in the UI task. */
void gui_hardware_test_handle_input(uint32_t flags, int32_t encoder_delta);

#endif
