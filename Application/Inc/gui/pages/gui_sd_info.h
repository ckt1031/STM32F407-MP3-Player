#ifndef GUI_SD_INFO_H
#define GUI_SD_INFO_H

#include "lvgl.h"

/* Create page content in the UI task; screens remain owned by LVGL. */
void gui_sd_info_create(lv_obj_t *screen, lv_obj_t *home);

#endif
