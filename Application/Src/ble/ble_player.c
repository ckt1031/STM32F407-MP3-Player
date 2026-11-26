#include "ble/ble_player.h"

#include "audio/audio.h"
#include "cmsis_os2.h"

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

static bool ble_player_gain_valid(uint8_t value) {
  const int8_t gain = (int8_t)value;
  return gain >= AUDIO_EQ_GAIN_MIN_DB && gain <= AUDIO_EQ_GAIN_MAX_DB;
}

static bool ble_player_command_valid(uint8_t opcode, const uint8_t *value,
                                     size_t length) {
  switch (opcode) {
  case BLE_PLAYER_OP_PLAY:
  case BLE_PLAYER_OP_PAUSE:
  case BLE_PLAYER_OP_PREVIOUS:
  case BLE_PLAYER_OP_NEXT:
    return length == 1U;
  case BLE_PLAYER_OP_SET_VOLUME:
    return length == 2U && value[1] <= AUDIO_MAX_VOLUME;
  case BLE_PLAYER_OP_SET_FILTER:
    return length == 2U && value[1] < AUDIO_FILTER_COUNT;
  case BLE_PLAYER_OP_SET_EQ:
    return length == 4U && ble_player_gain_valid(value[1]) &&
           ble_player_gain_valid(value[2]) &&
           ble_player_gain_valid(value[3]);
  case BLE_PLAYER_OP_SET_SPEED:
    return length == 2U && value[1] < AUDIO_SPEED_COUNT;
  default:
    return false;
  }
}

void ble_player_write(const uint8_t *value, size_t length) {
  if (length == 0U) {
    return;
  }
  uint8_t opcode = value[0];
  if (!ble_player_command_valid(opcode, value, length)) {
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
