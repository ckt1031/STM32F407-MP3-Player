#ifndef BLE_LINK_H
#define BLE_LINK_H

/* Owns the ESP32 UART session and BLE configuration. Exits on link failure. */
void ble_link_task(void *argument);

#endif
