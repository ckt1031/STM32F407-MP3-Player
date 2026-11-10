#ifndef BLE_PLAYER_H
#define BLE_PLAYER_H

#include <stdbool.h>
#include <stdint.h>

#define BLE_PLAYER_TITLE_SIZE 65U

typedef struct {
  uint8_t opcode;
  uint8_t value[3];
} ble_player_command_t;

/* The link task produces commands; the UI task consumes them. A full queue
 * drops the incoming command. A successful GATT write is not an application
 * acknowledgement. */
bool ble_player_init(void);
void ble_player_write(const char *hex);
bool ble_player_take_command(ble_player_command_t *command);
/* UI publishes the selected filename; the link task consumes the latest one. */
void ble_player_set_title(const char *title);
bool ble_player_process(bool (*command)(const char *, const char *),
                        bool connected);
void ble_player_reset(void);

#endif
