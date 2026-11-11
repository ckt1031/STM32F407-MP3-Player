#include "ble/ble_event.h"

#include "ble/ble_player.h"
#include "ble/ble_profile.h"

#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

/* The link task handles events and sends commands. UI and phone LED requests
 * share a latest-value mailbox; the link task applies them between commands. */
typedef enum {
  LED_REQUEST_NONE,
  LED_REQUEST_OFF,
  LED_REQUEST_ON,
  LED_REQUEST_INVALID,
} led_request_t;

static atomic_int led_request;
static bool led_on; /* Last value confirmed by the ESP32. */
static unsigned int connected_devices;

void ble_event_request_led(bool on) {
  atomic_store(&led_request, on ? LED_REQUEST_ON : LED_REQUEST_OFF);
}

static bool ble_event_apply_led(bool (*command)(const char *, const char *)) {
  led_request_t request =
      (led_request_t)atomic_exchange(&led_request, LED_REQUEST_NONE);
  if (request == LED_REQUEST_NONE) {
    return true;
  }

  bool valid = request != LED_REQUEST_INVALID;
  bool ok = true;
  if (valid) {
    bool on = request == LED_REQUEST_ON;
    ok = command(on ? "LED_ON" : "LED_OFF", on ? "OK LED_ON" : "OK LED_OFF");
    if (ok) {
      led_on = on;
    }
  }
  if (ok) {
    /* Invalid writes restore the last confirmed value. */
    ok = command(led_on ? "BLE_CHAR_SET " BLE_PROFILE_LED_SERVICE " "
                          BLE_PROFILE_LED_CHAR " 01"
                        : "BLE_CHAR_SET " BLE_PROFILE_LED_SERVICE " "
                          BLE_PROFILE_LED_CHAR " 00",
                 "OK BLE_CHAR_SET");
  }
  if (ok && valid && connected_devices > 0U) {
    ok = command("BLE_CHAR_NOTIFY " BLE_PROFILE_LED_SERVICE " "
                 BLE_PROFILE_LED_CHAR, "OK BLE_CHAR_NOTIFY");
  }
  if (!ok) {
    /* A newer request wins if it arrived while a command was in flight. */
    int expected = LED_REQUEST_NONE;
    (void)atomic_compare_exchange_strong(&led_request, &expected, request);
  }
  return ok;
}

/* Link-task-owned connection state. */
static bool disconnected;

/* Forget state that belongs to the previous ESP32 BLE session. Feature handlers
 * reset their own confirmed values while preserving pending requests. */
void ble_event_reset(void) {
  disconnected = false;
  connected_devices = 0U;
  led_on = false;
  ble_player_reset();
}

/* Parse the service UUID, characteristic UUID, and hex payload of one BLE_WRITE
 * event, then route it to the owning feature handler. */
static void ble_event_write(const char *event) {
  char service[37];
  char characteristic[37];
  int value_offset = 0;
  int fields =
      sscanf(event, "%36s %36s %n", service, characteristic, &value_offset);
  if (fields != 2 || value_offset == 0)
    return;

  const char *value = event + value_offset;
  if (strcasecmp(service, BLE_PLAYER_SERVICE) == 0 &&
      strcasecmp(characteristic, BLE_PLAYER_COMMAND) == 0) {
    ble_player_write(value);
  } else if (strcasecmp(service, BLE_PROFILE_LED_SERVICE) == 0 &&
      strcasecmp(characteristic, BLE_PROFILE_LED_CHAR) == 0) {
    if (strcmp(value, "00") == 0) {
      ble_event_request_led(false);
    } else if (strcmp(value, "01") == 0) {
      ble_event_request_led(true);
    } else {
      atomic_store(&led_request, LED_REQUEST_INVALID);
    }
  }
}

/* Entry point for unsolicited lines. It must not transmit UART commands: it
 * only records connections and the latest phone request for the link loop. */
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

/* Consume the one-shot disconnect signal. */
bool ble_event_take_disconnect(void) {
  bool result = disconnected;
  disconnected = false;
  return result;
}

/* Publish LED and player state through the serialized link. */
bool ble_event_process(bool (*command)(const char *, const char *)) {
  return ble_event_apply_led(command) &&
         ble_player_process(command, connected_devices > 0U);
}
