#ifndef GUI_PAGE_H
#define GUI_PAGE_H

#include "lvgl.h"

/* Create the standard back button and right-aligned page title. */
void gui_page_create_header(lv_obj_t *screen, lv_obj_t *home,
                            const char *title);

#endif
