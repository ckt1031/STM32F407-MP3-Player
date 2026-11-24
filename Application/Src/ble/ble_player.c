#include "ble/ble_player.h"

#include "audio/audio.h"
#include "cmsis_os2.h"

#ifdef AUDIO_BENCHMARK_INTEGRATION
#include "display/ili9341.h"
#endif

#include <stdio.h>
#include <string.h>

static osMessageQueueId_t commands;
static osMessageQueueId_t titles;
static uint8_t last_status[BLE_PLAYER_STATUS_LENGTH];
static bool status_valid;
static char current_title[BLE_PLAYER_TITLE_SIZE];

bool ble_player_init(void) {
  commands = osMessageQueueNew(8U, sizeof(ble_player_command_t), NULL);
  titles = osMessageQueueNew(1U, BLE_PLAYER_TITLE_SIZE, NULL);
  return commands != NULL && titles != NULL;
}

void ble_player_write(const uint8_t *value, size_t length) {
  if (length == 0U) {
    return;
  }
  uint8_t opcode = value[0];
  /*
   * The first byte is the opcode. The remaining bytes are the payload.
   * 0x01 play, 0x02 pause, 0x03 previous track, 0x04 next track (no payload).
   * 0x10 set volume (one byte, 0 to AUDIO_MAX_VOLUME percent).
   * 0x11 select an audio filter (one byte, audio_filter_t).
   * 0x12 set bass, mid, and treble (three signed bytes, -12 to +12 dB each).
   * 0x13 select a playback speed (one byte, audio_speed_t).
   */
  bool valid =
      (opcode >= 1U && opcode <= 4U && length == 1U) ||
      (opcode == 0x10U && length == 2U && value[1] <= AUDIO_MAX_VOLUME) ||
      (opcode == 0x11U && length == 2U && value[1] < AUDIO_FILTER_COUNT) ||
      (opcode == 0x12U && length == 4U && (int8_t)value[1] >= -12 &&
       (int8_t)value[1] <= 12 && (int8_t)value[2] >= -12 &&
       (int8_t)value[2] <= 12 && (int8_t)value[3] >= -12 &&
       (int8_t)value[3] <= 12) ||
      (opcode == 0x13U && length == 2U && value[1] < AUDIO_SPEED_COUNT);
#ifdef AUDIO_BENCHMARK_INTEGRATION
  valid = valid ||
          (opcode == BLE_PLAYER_TEST_TAP && length == 4U &&
           value[1] < ILI9341_WIDTH &&
           ((unsigned)value[2] | ((unsigned)value[3] << 8U)) < ILI9341_HEIGHT);
#endif
  if (!valid) {
    return;
  }
  ble_player_command_t request = {opcode, {0, 0, 0}};
  if (length > 1U) {
    memcpy(request.value, &value[1], length - 1U);
  }
  if (osMessageQueuePut(commands, &request, 0, 0) != osOK) {
    printf("BLE: player command queue full\r\n");
  }
}

bool ble_player_take_command(ble_player_command_t *command) {
  return osMessageQueueGet(commands, command, NULL, 0) == osOK;
}

void ble_player_set_title(const char *title) {
  char value[BLE_PLAYER_TITLE_SIZE] = {0};
  size_t length = strlen(title);
  if (length >= sizeof(value)) {
    length = sizeof(value) - 1U;
    /* Do not split a UTF-8 sequence at the byte limit. */
    while (length > 0U && ((unsigned char)title[length] & 0xC0U) == 0x80U) {
      --length;
    }
  }
  memcpy(value, title, length);
  /* Keep the latest selection if the link has not consumed the last one. */
  char discarded[BLE_PLAYER_TITLE_SIZE];
  (void)osMessageQueueGet(titles, discarded, NULL, 0);
  (void)osMessageQueuePut(titles, value, 0, 0);
}

void ble_player_reset(void) { status_valid = false; }

uint8_t ble_player_process(void) {
  uint8_t changes = 0U;
  audio_state_t state = audio_get_state();
  audio_eq_t eq = audio_get_eq();
  uint8_t status[BLE_PLAYER_STATUS_LENGTH] = {state == AUDIO_PLAYING  ? 1U
                                              : state == AUDIO_PAUSED ? 2U
                                                                      : 0U,
                                              audio_get_volume(),
                                              (uint8_t)audio_get_filter(),
                                              (uint8_t)eq.bass,
                                              (uint8_t)eq.mid,
                                              (uint8_t)eq.treble,
                                              (uint8_t)audio_get_speed()};
  if (!status_valid || memcmp(status, last_status, sizeof(status)) != 0) {
    memcpy(last_status, status, sizeof(status));
    status_valid = true;
    changes |= BLE_PLAYER_STATUS_CHANGED;
  }

  char title[BLE_PLAYER_TITLE_SIZE];
  if (osMessageQueueGet(titles, title, NULL, 0) == osOK) {
    memcpy(current_title, title, sizeof(title));
    changes |= BLE_PLAYER_TRACK_CHANGED;
  }
  return changes;
}

void ble_player_status(uint8_t status[BLE_PLAYER_STATUS_LENGTH]) {
  memcpy(status, last_status, sizeof(last_status));
}

uint16_t ble_player_track(uint8_t *value) {
  size_t length = strlen(current_title);
  value[0] = current_title[0] != '\0' ? 1U : 0U;
  memcpy(&value[1], current_title, length);
  return (uint16_t)(length + 1U);
}
