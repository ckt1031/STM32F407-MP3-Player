#include "ble/ble_player.h"

#include "audio/audio.h"
#include "ble/ble_profile.h"
#include "cmsis_os2.h"

#include <stdio.h>
#include <string.h>

static osMessageQueueId_t commands;
static osMessageQueueId_t titles;
static uint8_t last_status[6];
static bool status_valid;
static char current_title[BLE_PLAYER_TITLE_SIZE];
static bool title_valid;

bool ble_player_init(void) {
  commands = osMessageQueueNew(8U, sizeof(ble_player_command_t), NULL);
  titles = osMessageQueueNew(1U, BLE_PLAYER_TITLE_SIZE, NULL);
  return commands != NULL && titles != NULL;
}

static int hex_digit(char c) {
  if (c >= '0' && c <= '9')
    return c - '0';
  if (c >= 'a' && c <= 'f')
    return c - 'a' + 10;
  if (c >= 'A' && c <= 'F')
    return c - 'A' + 10;
  return -1;
}

void ble_player_write(const char *hex) {
  size_t length = strlen(hex);
  if (length != 2U && length != 4U && length != 8U)
    return;
  uint8_t bytes[4] = {0};
  for (size_t i = 0; i < length / 2U; ++i) {
    int high = hex_digit(hex[i * 2U]);
    int low = hex_digit(hex[i * 2U + 1U]);
    if (high < 0 || low < 0)
      return;
    bytes[i] = (uint8_t)(high * 16 + low);
  }
  if (!((bytes[0] >= 1U && bytes[0] <= 4U && length == 2U) ||
        (bytes[0] == 0x10U && length == 4U && bytes[1] <= 100U) ||
        (bytes[0] == 0x11U && length == 4U && bytes[1] < AUDIO_FILTER_COUNT) ||
        (bytes[0] == 0x12U && length == 8U && (int8_t)bytes[1] >= -12 &&
         (int8_t)bytes[1] <= 12 && (int8_t)bytes[2] >= -12 &&
         (int8_t)bytes[2] <= 12 && (int8_t)bytes[3] >= -12 &&
         (int8_t)bytes[3] <= 12)))
    return;
  ble_player_command_t request = {bytes[0], {bytes[1], bytes[2], bytes[3]}};
  if (osMessageQueuePut(commands, &request, 0, 0) != osOK)
    printf("BLE: player command queue full\r\n");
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
    while (length > 0U && ((unsigned char)title[length] & 0xC0U) == 0x80U)
      --length;
  }
  memcpy(value, title, length);
  /* Keep the latest selection if the link has not consumed the last one. */
  char discarded[BLE_PLAYER_TITLE_SIZE];
  (void)osMessageQueueGet(titles, discarded, NULL, 0);
  (void)osMessageQueuePut(titles, value, 0, 0);
}

void ble_player_reset(void) {
  status_valid = false;
  title_valid = false;
}

bool ble_player_process(bool (*command)(const char *, const char *),
                        bool connected) {
  audio_state_t state = audio_get_state();
  audio_eq_t eq = audio_get_eq();
  uint8_t status[6] = {state == AUDIO_PLAYING  ? 1U
                       : state == AUDIO_PAUSED ? 2U
                                               : 0U,
                       audio_get_volume(),
                       (uint8_t)audio_get_filter(),
                       (uint8_t)eq.bass,
                       (uint8_t)eq.mid,
                       (uint8_t)eq.treble};
  char text[224];
  if (!status_valid || memcmp(status, last_status, sizeof(status)) != 0) {
    snprintf(text, sizeof(text), "BLE_CHAR_SET %s %s %02X%02X%02X%02X%02X%02X",
             BLE_PLAYER_SERVICE, BLE_PLAYER_STATUS, status[0], status[1],
             status[2], status[3], status[4], status[5]);
    if (!command(text, "OK BLE_CHAR_SET"))
      return false;
    memcpy(last_status, status, sizeof(status));
    status_valid = true;
    if (connected &&
        !command("BLE_CHAR_NOTIFY " BLE_PLAYER_SERVICE " " BLE_PLAYER_STATUS,
                 "OK BLE_CHAR_NOTIFY"))
      return false;
  }
  char title[BLE_PLAYER_TITLE_SIZE];
  if (osMessageQueueGet(titles, title, NULL, 0) == osOK) {
    memcpy(current_title, title, sizeof(title));
    title_valid = false;
  }
  if (!title_valid) {
    int length = snprintf(text, sizeof(text), "BLE_CHAR_SET %s %s %02X",
                          BLE_PLAYER_SERVICE, BLE_PLAYER_TRACK,
                          current_title[0] != '\0' ? 1 : 0);
    for (size_t i = 0; current_title[i] != '\0'; ++i)
      length += snprintf(text + length, sizeof(text) - (size_t)length, "%02X",
                         (unsigned char)current_title[i]);
    if (!command(text, "OK BLE_CHAR_SET"))
      return false;
    title_valid = true;
    if (connected && !command("BLE_CHAR_NOTIFY " BLE_PLAYER_SERVICE
                              " " BLE_PLAYER_TRACK_CHANGED,
                              "OK BLE_CHAR_NOTIFY"))
      return false;
  }
  return true;
}
