#ifndef UI_MUSIC_H
#define UI_MUSIC_H

#include "ui/screen.h"

/* Open the music library, which is the UI root. */
void music_open(void);
/* Called by the screen module when showing a screen. */
void music_screen_entered(const ui_screen_t *screen);
void music_handle_controls(const ui_input_t *input);

/* Apply BLE player commands from the UI task, regardless of the active page. */
void music_service(void);

#endif
