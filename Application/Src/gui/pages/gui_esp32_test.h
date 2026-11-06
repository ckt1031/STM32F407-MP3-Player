#ifndef GUI_ESP32_TEST_H
#define GUI_ESP32_TEST_H

#include "lvgl.h"

/* Create page content in the UI task; screens remain owned by LVGL. */
void gui_esp32_test_create(lv_obj_t *screen, lv_obj_t *home);

#endif
