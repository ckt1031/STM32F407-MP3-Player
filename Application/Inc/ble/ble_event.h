#ifndef BLE_EVENT_H
#define BLE_EVENT_H

#include <stdbool.h>

/* BLE event orchestrator for the unsolicited lines emitted by the ESP32.
 * It tracks connections and routes writes to feature handlers. */

/* Link task only: reset connection state and all feature-handler session state.
 * Pending feature requests remain queued for processing after BLE setup. */
void ble_event_reset(void);
/* Called by the link task for unsolicited lines, including during commands.
 * This only records state; it never transmits a UART command. */
void ble_event_handle(const char *line);
bool ble_event_take_disconnect(void);
/* The latest LED request replaces any pending request. Safe from tasks. */
void ble_event_request_led(bool on);
/* Apply pending feature requests from BLE writes or the UI. The LED handler is
 * the only handler today; future feature handlers are sequenced here. Called by
 * the link task outside a UART command. */
bool ble_event_process(bool (*command)(const char *, const char *));

#endif
