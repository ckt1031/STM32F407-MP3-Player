#ifndef BLE_LINK_H
#define BLE_LINK_H

#include <stdbool.h>

#define BLE_LINK_STATUS_SIZE 64U

/* Owns the ESP32 UART session and BLE configuration in its task. */
void ble_link_task(void *argument);

/* UI task only: one outstanding request. False means busy or unavailable.
 * Poll take_status after acceptance; it copies the reply or failure text.
 * Do not request again until the previous result has been taken. */
bool ble_link_request_status(void);
bool ble_link_take_status(char response[BLE_LINK_STATUS_SIZE]);

#endif
