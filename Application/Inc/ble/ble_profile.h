#ifndef BLE_PROFILE_H
#define BLE_PROFILE_H

#include <stdbool.h>

/* Debug LED service used by the round-trip test. */
#define BLE_PROFILE_LED_SERVICE "8f330010-6bc0-4c2d-9f38-135d81c01a00"
#define BLE_PROFILE_LED_CHAR "8f330011-6bc0-4c2d-9f38-135d81c01a00"

/* Link task only. Send the ordered service, characteristic, value, and
 * BLE_START commands through the supplied synchronous command function. */
bool ble_profile_configure(bool (*command)(const char *, const char *));

#endif
