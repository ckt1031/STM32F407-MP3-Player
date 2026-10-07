#ifndef UI_STATUS_H
#define UI_STATUS_H

#include <stdbool.h>

/* Messages sent to the UI task through UserInterfaceQueueHandle. */
void ui_post_esp_connection_status(bool connected);
void ui_process_messages(void);

#endif
