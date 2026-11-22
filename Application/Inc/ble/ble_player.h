#ifndef BLE_PLAYER_H
#define BLE_PLAYER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define BLE_PLAYER_TITLE_SIZE 65U
#define BLE_PLAYER_STATUS_LENGTH 7U

#define BLE_PLAYER_STATUS_CHANGED 0x01U
#define BLE_PLAYER_TRACK_CHANGED 0x02U

#ifdef AUDIO_BENCHMARK_INTEGRATION
/* Opcode payload is one byte for x and two little-endian bytes for y. */
#define BLE_PLAYER_TEST_TAP 0x80U
#endif

typedef struct {
  uint8_t opcode;
  uint8_t value[3];
} ble_player_command_t;

/* The BLE task produces commands; the UI task consumes them. A full queue
 * drops the incoming command. */
bool ble_player_init(void);
/* Parse one Player Control Command write. Invalid values are ignored. */
void ble_player_write(const uint8_t *value, size_t length);
bool ble_player_take_command(ble_player_command_t *command);
/* UI publishes the selected filename; the BLE task consumes the latest one. */
void ble_player_set_title(const char *title);
void ble_player_reset(void);
/* Refresh the published state and consume the latest title. BLE task only. */
uint8_t ble_player_process(void);
/* Snapshots for ATT reads and notifications. BLE task only. */
void ble_player_status(uint8_t status[BLE_PLAYER_STATUS_LENGTH]);
/* Returns the availability byte followed by the UTF-8 title. */
uint16_t ble_player_track(uint8_t *value);

#endif
