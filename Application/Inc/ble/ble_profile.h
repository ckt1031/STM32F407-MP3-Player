#ifndef BLE_PROFILE_H
#define BLE_PROFILE_H

#include <stdbool.h>

#define BLE_PLAYER_SERVICE "4bbaba4d-45cf-4cfc-bbd0-c41d84b0216f"
#define BLE_PLAYER_COMMAND "c6ce06bb-6d21-4e13-9e1e-d91e1572b8a7"
#define BLE_PLAYER_STATUS "2475b3ef-ed40-40eb-8bb5-74779352d3ea"
#define BLE_PLAYER_TRACK "aa25c6b1-07d8-4158-872e-7c27a0f29cea"
#define BLE_PLAYER_TRACK_CHANGED "969a195c-e8a0-4f29-9c39-217f466b8d08"

/* Debug LED service used by the round-trip test. */
#define BLE_PROFILE_LED_SERVICE "8f330010-6bc0-4c2d-9f38-135d81c01a00"
#define BLE_PROFILE_LED_CHAR "8f330011-6bc0-4c2d-9f38-135d81c01a00"

/* Link task only. Send the ordered service, characteristic, value, and
 * BLE_START commands through the supplied synchronous command function. */
bool ble_profile_configure(bool (*command)(const char *, const char *));

#endif
