#ifndef BLE_LINK_H
#define BLE_LINK_H

/* Owns USART2 and the ESP32 BLE configuration in its task. */
void ble_link_task(void *argument);

#endif
