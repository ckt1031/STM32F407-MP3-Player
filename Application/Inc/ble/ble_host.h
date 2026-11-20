#ifndef BLE_HOST_H
#define BLE_HOST_H

/* Owns the BTstack run loop and the ESP32-S3 HCI link. Never returns. */
void ble_host_task(void *argument);

#endif
