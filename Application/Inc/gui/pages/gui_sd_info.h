#ifndef GUI_SD_INFO_H
#define GUI_SD_INFO_H

#include "lvgl.h"

/* Create page content in the UI task; screens remain owned by LVGL. */
void gui_sd_info_create(lv_obj_t *screen, lv_obj_t *home);
/* Run in the UI task after STORAGE_INFO_READY_FLAG. */
void gui_sd_info_ready(void);

#endif
