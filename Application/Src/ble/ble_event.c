#include "ble/ble_event.h"

#include "ble/ble_event_led.h"
#include "ble/ble_player.h"
#include "ble/ble_profile.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

/*
 * BLE event orchestrator.
 *
 * The ESP32 emits unsolicited lines for connection changes and phone writes.
 * ble_event_handle() records connection state and routes each write to the
 * feature handler that owns its service and characteristic. Handlers do not
 * transmit UART commands because an event can arrive while a reply is pending.
 *
 * ble_event_process() later gives each handler a chance to apply pending state
 * through the normal synchronous command path. Add future handlers here and
 * keep ble_link.c independent of feature-specific BLE events.
 */

/* Link-task-owned connection state. */
static bool disconnected;
static unsigned int connected_devices;

/* Forget state that belongs to the previous ESP32 BLE session. Feature handlers
 * reset their own confirmed values while preserving pending requests. */
void ble_event_reset(void) {
  disconnected = false;
  connected_devices = 0U;
  ble_event_led_reset();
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
    ble_event_led_handle_write(value);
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

static bool ble_event_has_connections(void) { return connected_devices > 0U; }

/* Publish the latest LED request. Safe from the UI task and link task. */
void ble_event_request_led(bool on) {
  ble_event_led_request(on);
}

/* Republish cached player values after a damaged UART transaction. The BLE
 * connection remains active, so its connection count must be retained. */
void ble_event_resync(void) { ble_player_reset(); }

/* Publish LED and player state through the serialized link. */
bool ble_event_process(bool (*command)(const char *, const char *)) {
  return ble_event_led_process(command, ble_event_has_connections()) &&
         ble_player_process(command, ble_event_has_connections());
}
