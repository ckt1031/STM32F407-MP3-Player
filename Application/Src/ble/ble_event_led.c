#include "ble/ble_event_led.h"

#include "ble/ble_profile.h"

#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

/*
 * Debug LED BLE handler.
 *
 * Phone writes publish a latest-value request; they do not transmit UART
 * commands directly. The orchestrator later calls ble_event_led_process(),
 * outside a reply wait, to apply the request through the normal command path.
 */

typedef enum {
  LED_REQUEST_NONE,
  LED_REQUEST_OFF,
  LED_REQUEST_ON,
  LED_REQUEST_INVALID,
} led_request_t;

/* Latest-value mailbox, not a FIFO: a newer request replaces an older one. */
static atomic_int led_request;
/* Last LED state confirmed by the ESP32 in this BLE session. */
static bool led_on;

/* Forget the previous session's confirmed value. Pending requests survive
 * because they are still meaningful after the peer is reconfigured. */
void ble_event_led_reset(void) { led_on = false; }

/* A write is valid only when it contains exactly one byte, encoded as "00" or
 * "01". Invalid writes request restoration of the last confirmed value. */
void ble_event_led_handle_write(const char *value) {
  if (strcmp(value, "00") == 0) {
    ble_event_led_request(false);
  } else if (strcmp(value, "01") == 0) {
    ble_event_led_request(true);
  } else {
    atomic_store(&led_request, LED_REQUEST_INVALID);
  }
}

/* Publish the latest LED request. Safe from the UI task and link task. */
void ble_event_led_request(bool on) {
  atomic_store(&led_request, on ? LED_REQUEST_ON : LED_REQUEST_OFF);
}

/* Apply one coalesced LED request in protocol order:
 *
 * 1. Change the physical LED, unless the request is invalid.
 * 2. Update the cached GATT value, including rollback for an invalid write.
 * 3. Notify connected clients only after a confirmed change.
 *
 * A failed command leaves the request pending in the caller for a later
 * retry. */
static bool ble_event_led_apply(led_request_t request,
                                bool (*command)(const char *, const char *),
                                bool has_connections) {
  if (request == LED_REQUEST_NONE)
    return true;

  bool confirmed = false;
  if (request == LED_REQUEST_ON) {
    confirmed = command("LED_ON", "OK LED_ON");
  } else if (request == LED_REQUEST_OFF) {
    confirmed = command("LED_OFF", "OK LED_OFF");
  }
  if (request != LED_REQUEST_INVALID && !confirmed)
    return false;
  if (confirmed)
    led_on = request == LED_REQUEST_ON;

  /* Restore the confirmed GATT value for an invalid write. */
  char text[128];
  (void)snprintf(text, sizeof(text), "BLE_CHAR_SET %s %s %02X",
                 BLE_PROFILE_LED_SERVICE, BLE_PROFILE_LED_CHAR,
                 led_on ? 1U : 0U);
  if (!command(text, "OK BLE_CHAR_SET"))
    return false;
  if (!confirmed || !has_connections)
    return true;
  (void)snprintf(text, sizeof(text), "BLE_CHAR_NOTIFY %s %s",
                 BLE_PROFILE_LED_SERVICE, BLE_PROFILE_LED_CHAR);
  return command(text, "OK BLE_CHAR_NOTIFY");
}

/* Detach and apply the latest request. If any command fails, put the request
 * back only when no newer request arrived while the commands were running. */
bool ble_event_led_process(bool (*command)(const char *, const char *),
                           bool has_connections) {
  led_request_t request =
      (led_request_t)atomic_exchange(&led_request, LED_REQUEST_NONE);
  bool result = ble_event_led_apply(request, command, has_connections);
  if (!result) {
    /* Reapply an interrupted request after peer reconfiguration, unless a
     * newer request has already replaced it. */
    int expected = LED_REQUEST_NONE;
    (void)atomic_compare_exchange_strong(&led_request, &expected, request);
  }
  return result;
}
