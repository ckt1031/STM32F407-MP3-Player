#ifndef UI_MUSIC_H
#define UI_MUSIC_H

void ui_open_music(void);

/* Apply BLE player commands from the UI task, regardless of the active page. */
void music_service(void);

#endif
