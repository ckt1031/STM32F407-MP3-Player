#ifndef BLE_PROFILE_H
#define BLE_PROFILE_H

#include <stdbool.h>
#include <stdint.h>

/* Builds the Device Information and Player Control services. */
void ble_profile_init(void);
/* Change permissions only while no clients are connected. BLE task only. */
void ble_profile_set_secure(bool secure);
void ble_profile_connected(uint16_t connection);
void ble_profile_disconnected(uint16_t connection);
/* changes is the ble_player_process() result. BLE task only. */
void ble_profile_update(uint8_t changes);
/* CCCD state for the on-device BLE test page. BLE task only. */
bool ble_profile_status_subscribed(uint16_t connection);
bool ble_profile_track_subscribed(uint16_t connection);
/* Queue status and track-changed notifications even if the player state has
 * not changed. BLE task only; subscribers still gate actual transmission. */
void ble_profile_test_notify(uint16_t connection);

#endif
