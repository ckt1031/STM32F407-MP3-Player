#ifndef BLE_EVENT_H
#define BLE_EVENT_H

#include <stdbool.h>

#define LED_SERVICE "8f330010-6bc0-4c2d-9f38-135d81c01a00"
#define LED_CHAR "8f330011-6bc0-4c2d-9f38-135d81c01a00"

/* Link task only: forget peer connections and confirmed LED state after boot.
 * Pending LED requests remain queued for processing after BLE setup. */
void ble_event_reset(void);
// Called by the link task for unsolicited lines, including during commands.
void ble_event_handle(const char *line);
bool ble_event_take_disconnect(void);
/* The latest LED request replaces any pending request. Safe from tasks. */
void ble_event_request_led(bool on);
/* Process LED requests from BLE writes or other tasks (such as the UI).
 * Called by the link task outside a UART command. Failed requests stay pending
 * for peer reconfiguration unless superseded by a newer request. */
bool ble_event_process(bool (*command)(const char *, const char *));

#endif
