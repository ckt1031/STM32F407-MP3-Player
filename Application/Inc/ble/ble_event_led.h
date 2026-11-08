#ifndef BLE_EVENT_LED_H
#define BLE_EVENT_LED_H

#include <stdbool.h>

/* Debug LED event handler. Called by the ble_event orchestrator; this module
 * owns LED validation, request coalescing, and BLE command ordering. */

/* Link task only: forget the value confirmed for the previous BLE session. */
void ble_event_led_reset(void);

/* Validate one hex-encoded payload from BLE_WRITE and publish its request. */
void ble_event_led_handle_write(const char *value);

/* The latest request replaces any pending request. Safe from the UI task. */
void ble_event_led_request(bool on);

/* Apply the latest request through the synchronous command callback. A failed
 * command leaves the request pending unless a newer request supersedes it. */
bool ble_event_led_process(bool (*command)(const char *, const char *),
                           bool has_connections);

#endif
