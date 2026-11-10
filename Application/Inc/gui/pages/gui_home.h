#ifndef GUI_HOME_H
#define GUI_HOME_H

#include "lvgl.h"

/* Create page content in the UI task; screens remain owned by LVGL. */
void gui_home_create(lv_obj_t *screen, lv_obj_t *hardware_test,
                     lv_obj_t *firmware, lv_obj_t *esp32_test,
                     lv_obj_t *sd_info, lv_obj_t *music, lv_obj_t *touch_test);
void gui_home_set_navigation_mode(bool enabled);

#endif
