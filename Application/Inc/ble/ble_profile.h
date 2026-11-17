#ifndef BLE_PROFILE_H
#define BLE_PROFILE_H

#include <stdbool.h>
#include <stdint.h>

/* Builds the Device Information and Player Control services. */
void ble_profile_init(void);
void ble_profile_connected(uint16_t connection);
void ble_profile_disconnected(void);
/* changes is the ble_player_process() result. BLE task only. */
void ble_profile_update(uint8_t changes);
/* Send the queued notification now that ATT may transmit. BLE task only. */
void ble_profile_notify_now(void);
/* CCCD state for the on-device BLE test page. BLE task only. */
bool ble_profile_status_subscribed(void);
bool ble_profile_track_subscribed(void);
/* Queue status and track-changed notifications even if the player state has
 * not changed. BLE task only; subscribers still gate actual transmission. */
void ble_profile_test_notify(void);

#endif
