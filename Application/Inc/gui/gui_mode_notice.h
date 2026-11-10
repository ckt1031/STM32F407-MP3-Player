#ifndef GUI_MODE_NOTICE_H
#define GUI_MODE_NOTICE_H

#include <stdbool.h>

/* Initialize and show the message only from the UI task. */
void gui_mode_notice_init(void);
void gui_mode_notice_show(bool enabled);

#endif
