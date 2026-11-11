#include "ble/ble_event.h"
#include "ble/ble_profile.h"
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

static char sent[8][160];
static unsigned count;
static bool fail_first;
static bool replace_on_failure;

void ble_player_reset(void) {}
void ble_player_write(const char *value) { (void)value; }
bool ble_player_process(bool (*command)(const char *, const char *),
                        bool connected) {
  (void)command;
  (void)connected;
  return true;
}
static bool send_command(const char *command, const char *reply) {
  (void)reply;
  assert(count < 8U);
  snprintf(sent[count++], sizeof(sent[0]), "%s", command);
  if (fail_first && count == 1U) {
    if (replace_on_failure) ble_event_request_led(false);
    return false;
  }
  return true;
}
static void clear_sent(void) {
  count = 0U;
  fail_first = false;
  replace_on_failure = false;
}
int main(void) {
  ble_event_reset();
  ble_event_request_led(false);
  ble_event_request_led(true);
  assert(ble_event_process(send_command));
  assert(count == 2U && strcmp(sent[0], "LED_ON") == 0);
  assert(strcmp(sent[1], "BLE_CHAR_SET " BLE_PROFILE_LED_SERVICE " "
                         BLE_PROFILE_LED_CHAR " 01") == 0);

  clear_sent();
  ble_event_handle("BLE_CONNECTED");
  ble_event_handle("BLE_WRITE " BLE_PROFILE_LED_SERVICE " " BLE_PROFILE_LED_CHAR " 00");
  assert(ble_event_process(send_command));
  assert(count == 3U && strcmp(sent[0], "LED_OFF") == 0);
  assert(strstr(sent[1], " 00") != NULL);
  assert(strncmp(sent[2], "BLE_CHAR_NOTIFY ", 16U) == 0);

  clear_sent();
  ble_event_handle("BLE_WRITE " BLE_PROFILE_LED_SERVICE " " BLE_PROFILE_LED_CHAR " FF");
  assert(ble_event_process(send_command));
  assert(count == 1U && strstr(sent[0], " 00") != NULL);

  clear_sent();
  ble_event_request_led(true);
  fail_first = true;
  assert(!ble_event_process(send_command));
  clear_sent();
  ble_event_reset();
  assert(ble_event_process(send_command));
  assert(count == 2U && strcmp(sent[0], "LED_ON") == 0);

  clear_sent();
  ble_event_request_led(true);
  fail_first = true;
  replace_on_failure = true;
  assert(!ble_event_process(send_command));
  clear_sent();
  assert(ble_event_process(send_command));
  assert(count == 2U && strcmp(sent[0], "LED_OFF") == 0);
  puts("BLE LED event tests passed");
}
