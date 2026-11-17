#ifndef BLE_PROFILE_H
#define BLE_PROFILE_H

#include <stdint.h>

/* Builds the Device Information and Player Control services. */
void ble_profile_init(void);
void ble_profile_connected(uint16_t connection);
void ble_profile_disconnected(void);
/* changes is the ble_player_process() result. BLE task only. */
void ble_profile_update(uint8_t changes);
/* Send the queued notification now that ATT may transmit. BLE task only. */
void ble_profile_notify_now(void);

#endif
