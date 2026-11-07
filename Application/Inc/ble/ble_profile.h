#ifndef BLE_PROFILE_H
#define BLE_PROFILE_H

#include <stdbool.h>

#define BLE_PROFILE_LED_SERVICE "8f330010-6bc0-4c2d-9f38-135d81c01a00"
#define BLE_PROFILE_LED_CHAR "8f330011-6bc0-4c2d-9f38-135d81c01a00"

/* Link task only. Configure services and characteristics in the required
 * order, then start advertising. */
bool ble_profile_configure(bool (*command)(const char *, const char *));

#endif
