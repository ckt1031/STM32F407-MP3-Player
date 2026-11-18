#ifndef BLE_HOST_H
#define BLE_HOST_H

#include <stdbool.h>
#include <stdint.h>

#define BLE_HOST_DEVICE_NAME "ELEC3300 Music 32"

typedef struct {
  bool ready;
  bool advertising;
  bool connected;
  uint16_t connection_handle;
} ble_host_status_t;

typedef enum {
  BLE_HOST_COMMAND_DISCONNECT,
  BLE_HOST_COMMAND_ADVERTISE,
} ble_host_command_type_t;

typedef struct {
  ble_host_command_type_t type;
  uint16_t connection_handle;
} ble_host_command_t;

/* Creates the command queue. Called before the tasks start so the UI can queue
 * test actions immediately. */
bool ble_host_init(void);
/* Copy the latest BLE state. UI task. */
void ble_host_status_get(ble_host_status_t *status);
/* Queue a disconnect or advertising request. UI task; the BLE task applies
 * it from its status timer. */
bool ble_host_command_post(ble_host_command_t command);

/* Owns the BTstack run loop and the ESP32-S3 HCI link. Never returns. */
void ble_host_task(void *argument);

#endif
