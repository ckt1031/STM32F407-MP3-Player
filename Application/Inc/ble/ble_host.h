#ifndef BLE_HOST_H
#define BLE_HOST_H

#include <stdbool.h>
#include <stdint.h>

#define BLE_HOST_ADDRESS_SIZE 18U

typedef enum {
  BLE_HOST_STATE_STARTING,
  BLE_HOST_STATE_ADVERTISING,
  BLE_HOST_STATE_CONNECTED,
} ble_host_state_t;

typedef struct {
  ble_host_state_t state;
  /* Increments on each completed connection or disconnection event. */
  uint32_t connection_generation;
  bool address_available;
  char address[BLE_HOST_ADDRESS_SIZE];
} ble_host_status_t;

/* Create the BLE task's request queue and the cross-task status snapshot. */
bool ble_host_init(void);
/* Copy the latest snapshot without waiting. UI task only. */
bool ble_host_status_get(ble_host_status_t *status);
/* Queue a disconnect request for the BLE task. Returns false if the queue is
 * full. */
bool ble_host_disconnect(void);
/* Owns the BTstack run loop and the ESP32-S3 HCI link. Never returns. */
void ble_host_task(void *argument);

#endif
