#ifndef BLE_EVENT_H
#define BLE_EVENT_H

#include <stdbool.h>

#define LED_SERVICE "8f330010-6bc0-4c2d-9f38-135d81c01a00"
#define LED_CHAR "8f330011-6bc0-4c2d-9f38-135d81c01a00"

// Called by the link task for unsolicited lines, including during commands.
void ble_event_handle(const char *line);
bool ble_event_take_disconnect(void);
// Process pending events in the link task, outside a UART command.
bool ble_event_process(bool (*command)(const char *, const char *));

#endif
