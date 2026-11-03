#ifndef GUI_PAGES_H
#define GUI_PAGES_H

#include "lvgl.h"

/* Create page content in the UI task; screens remain owned by LVGL. */
void gui_home_create(lv_obj_t *screen, lv_obj_t *hardware_test);
void gui_hardware_test_create(lv_obj_t *screen, lv_obj_t *home);

#endif
