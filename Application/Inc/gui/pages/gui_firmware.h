#ifndef GUI_FIRMWARE_H
#define GUI_FIRMWARE_H

#include "lvgl.h"

/* Create page content in the UI task; screens remain owned by LVGL. */
void gui_firmware_create(lv_obj_t *screen, lv_obj_t *home);

#endif
