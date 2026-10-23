#ifndef BLE_H
#define BLE_H

#include <Arduino.h>

// Initialize once per boot with a 1-20 byte name. Does not start advertising.
bool ble_init(const String &deviceName);
// Start/stop advertising. Call ble_init() first; false means the request failed.
// Stopping advertising does not disconnect a phone that is already connected.
bool ble_start();
bool ble_stop();

#endif
