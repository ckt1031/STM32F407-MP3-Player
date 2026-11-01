#ifndef BLE_H
#define BLE_H

#include <Arduino.h>

// Initialize once per boot with a 1-20 byte name. Does not start advertising.
bool ble_init(const String &deviceName);
// Select JUST_WORKS or PASSKEY <six digits> once before adding services.
const char *ble_security(const String &mode);
// Configure before the first ble_start(). UUIDs come from STM32.
// These return a UART reply string; main.cpp sends the reply.
const char *ble_service_add(const String &serviceUuid,
                            const String &label = "");
const char *ble_char_add(const String &serviceUuid,
                         const String &characteristicUuid,
                         const String &properties,
                         const String &description = "");
// Set 1-512 bytes from hex pairs, before or after starting BLE.
const char *ble_char_set(const String &serviceUuid,
                         const String &characteristicUuid,
                         const String &hexValue);
// Request a notification of the stored value (up to 20 bytes).
// OK means requested, not confirmed delivery to a subscribed phone.
const char *ble_char_notify(const String &serviceUuid,
                            const String &characteristicUuid);
// Start/stop advertising. Call ble_init() first; false means the request
// failed. The first start starts every configured service and locks
// configuration. Stopping advertising does not disconnect a phone that is
// already connected.
bool ble_start();
bool ble_stop();
// Lifecycle token for SYSTEM_STATUS: UNINIT, READY, ADVERTISING, CONNECTED,
// STOPPED, or FAILED.
const char *ble_state_name();

#endif
