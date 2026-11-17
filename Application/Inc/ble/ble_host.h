#ifndef BLE_HOST_H
#define BLE_HOST_H

#include "ble/ble_limits.h"
#include <stdbool.h>
#include <stdint.h>

#define BLE_HOST_DEVICE_NAME "ELEC3300 Music 32"
#define BLE_HOST_ADDRESS_SIZE 6U
#define BLE_HOST_MAX_CONNECTIONS BLE_MAX_CONNECTIONS

typedef enum {
  BLE_HOST_HCI_OFF = 0,
  BLE_HOST_HCI_INITIALIZING,
  BLE_HOST_HCI_WORKING,
  BLE_HOST_HCI_HALTING,
  BLE_HOST_HCI_SLEEPING,
  BLE_HOST_HCI_FALLING_ASLEEP,
  BLE_HOST_HCI_UNKNOWN,
} ble_host_hci_state_t;

typedef struct {
  uint16_t connection_handle;
  uint8_t peer_address[BLE_HOST_ADDRESS_SIZE];
  bool status_subscribed;
  bool track_subscribed;
} ble_host_connection_t;

typedef struct {
  ble_host_hci_state_t hci_state;
  bool advertising;
  bool secure;
  bool pairing_pending;
  uint16_t pairing_handle;
  uint32_t pairing_code;
  uint32_t pairing_id;
  uint8_t connection_count;
  ble_host_connection_t connections[BLE_HOST_MAX_CONNECTIONS];
  uint8_t local_address[BLE_HOST_ADDRESS_SIZE];
  uint32_t uart_errors;
  uint32_t uart_overruns;
} ble_host_status_t;

typedef enum {
  BLE_HOST_COMMAND_DISCONNECT,
  BLE_HOST_COMMAND_ADVERTISE,
  BLE_HOST_COMMAND_TEST_NOTIFY,
  BLE_HOST_COMMAND_SET_SECURITY,
  BLE_HOST_COMMAND_PAIR_ACCEPT,
  BLE_HOST_COMMAND_PAIR_REJECT,
} ble_host_command_type_t;

typedef struct {
  ble_host_command_type_t type;
  uint16_t connection_handle;
  uint32_t value;
} ble_host_command_t;

/* Creates the debug snapshot lock and command queue. Called before the tasks
 * start so the UI can read state and queue test actions immediately. */
bool ble_host_debug_init(void);
/* Copy the latest BLE state. UI task; returns false if a snapshot is being
 * published, in which case the caller should retain its previous copy. */
bool ble_host_debug_snapshot(ble_host_status_t *status);
/* Queue a device-specific disconnect/notification test, or advertising. UI
 * task; the BLE task applies it from its status timer. */
bool ble_host_debug_command(ble_host_command_t command);

/* Owns the BTstack run loop and the ESP32-S3 HCI link. Never returns. */
void ble_host_task(void *argument);

#endif
