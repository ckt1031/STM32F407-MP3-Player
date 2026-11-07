#include "ble/ble_event.h"
#include "ble/ble_profile.h"

#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

typedef enum {
  LED_REQUEST_NONE,
  LED_REQUEST_OFF,
  LED_REQUEST_ON,
  LED_REQUEST_INVALID,
} led_request_t;

static bool disconnected;
static unsigned int connected_devices;
static atomic_int led_request;
static bool led_on;

void ble_event_reset(void) {
  disconnected = false;
  connected_devices = 0U;
  led_on = false;
}

static void ble_event_led_write(const char *value) {
  if (strcmp(value, "00") == 0) {
    ble_event_request_led(false);
  } else if (strcmp(value, "01") == 0) {
    ble_event_request_led(true);
  } else {
    atomic_store(&led_request, LED_REQUEST_INVALID);
  }
}

/* Dispatch writes by service and characteristic. Value is a hex string. */
static void ble_event_write(const char *event) {
  char service[37];
  char characteristic[37];
  int value_offset = 0;
  int fields =
      sscanf(event, "%36s %36s %n", service, characteristic, &value_offset);
  if (fields != 2 || value_offset == 0)
    return;

  const char *value = event + value_offset;
  if (strcasecmp(service, BLE_PROFILE_LED_SERVICE) == 0 &&
      strcasecmp(characteristic, BLE_PROFILE_LED_CHAR) == 0) {
    ble_event_led_write(value);
  }
}

void ble_event_handle(const char *line) {
  static const char write_prefix[] = "BLE_WRITE ";

  if (strcmp(line, "BLE_CONNECTED") == 0) {
    connected_devices++;
  } else if (strcmp(line, "BLE_DISCONNECTED") == 0) {
    if (connected_devices > 0U) {
      connected_devices--;
    }
    disconnected = true;
  } else if (strncmp(line, write_prefix, sizeof(write_prefix) - 1) == 0) {
    ble_event_write(line + sizeof(write_prefix) - 1);
  }
}

bool ble_event_take_disconnect(void) {
  bool result = disconnected;
  disconnected = false;
  return result;
}

static bool ble_event_has_connections(void) { return connected_devices > 0U; }

static bool ble_event_process_led(led_request_t request,
                                  bool (*command)(const char *, const char *)) {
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
  if (!confirmed || !ble_event_has_connections())
    return true;
  (void)snprintf(text, sizeof(text), "BLE_CHAR_NOTIFY %s %s",
                 BLE_PROFILE_LED_SERVICE, BLE_PROFILE_LED_CHAR);
  return command(text, "OK BLE_CHAR_NOTIFY");
}

void ble_event_request_led(bool on) {
  atomic_store(&led_request, on ? LED_REQUEST_ON : LED_REQUEST_OFF);
}

bool ble_event_process(bool (*command)(const char *, const char *)) {
  led_request_t request =
      (led_request_t)atomic_exchange(&led_request, LED_REQUEST_NONE);
  bool result = ble_event_process_led(request, command);
  if (!result) {
    /* Reapply an interrupted request after peer reconfiguration, unless a
     * newer request has already replaced it. */
    int expected = LED_REQUEST_NONE;
    (void)atomic_compare_exchange_strong(&led_request, &expected, request);
  }
  return result;
}
