#include "audio/audio.h"
#include "ble/ble_player.h"
#include "cmsis_os2.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct {
  unsigned size, count, capacity, head;
  unsigned char data[512];
} queue_t;
static queue_t queues[2];
static unsigned queue_count;
osMessageQueueId_t osMessageQueueNew(uint32_t count, uint32_t size,
                                     const void *attr) {
  (void)attr;
  queue_t *q = &queues[queue_count++];
  q->capacity = count;
  q->size = size;
  assert(count * size <= sizeof(q->data));
  return q;
}
osStatus_t osMessageQueuePut(osMessageQueueId_t queue, const void *value,
                             uint8_t priority, uint32_t timeout) {
  (void)priority;
  (void)timeout;
  queue_t *q = queue;
  if (q->count == q->capacity)
    return -1;
  memcpy(q->data + ((q->head + q->count) % q->capacity) * q->size, value,
         q->size);
  ++q->count;
  return osOK;
}
osStatus_t osMessageQueueGet(osMessageQueueId_t queue, void *value,
                             uint8_t *priority, uint32_t timeout) {
  (void)priority;
  (void)timeout;
  queue_t *q = queue;
  if (!q->count)
    return -1;
  memcpy(value, q->data + q->head * q->size, q->size);
  q->head = (q->head + 1) % q->capacity;
  --q->count;
  return osOK;
}
audio_state_t audio_get_state(void) { return AUDIO_PLAYING; }
uint8_t audio_get_volume(void) { return 50; }
audio_filter_t audio_get_filter(void) { return AUDIO_FILTER_LOW_PASS; }
audio_eq_t audio_get_eq(void) { return (audio_eq_t){-3, 0, 3}; }
static char sent[5][224];
static unsigned sent_count;
static bool send_command(const char *command, const char *reply) {
  (void)reply;
  assert(sent_count < 5);
  strcpy(sent[sent_count++], command);
  return true;
}
int main(void) {
  assert(ble_player_init());
  const char *bad[] = {"",         "0",          "00",       "0100",
                       "1065",     "1103",       "120D0000", "12F30000",
                       "12GG0000", "01 trailing"};
  for (unsigned i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
    ble_player_write(bad[i]);
  ble_player_command_t request;
  assert(!ble_player_take_command(&request));
  ble_player_write("01");
  ble_player_write("1064");
  ble_player_write("12F4000c");
  assert(ble_player_take_command(&request) && request.opcode == 1);
  assert(ble_player_take_command(&request) && request.opcode == 0x10 &&
         request.value[0] == 100);
  assert(ble_player_take_command(&request) && request.opcode == 0x12 &&
         request.value[0] == 244 && request.value[2] == 12);
  for (int i = 0; i < 9; ++i)
    ble_player_write("04");
  for (int i = 0; i < 8; ++i)
    assert(ble_player_take_command(&request));
  assert(!ble_player_take_command(&request));
  ble_player_set_title("Old");
  ble_player_set_title("New");
  assert(ble_player_process(send_command, true));
  assert(sent_count == 4);
  assert(strstr(sent[0], "013201FD0003"));
  assert(strstr(sent[2], "014E6577"));
  sent_count = 0;
  assert(ble_player_process(send_command, true) && sent_count == 0);
  char title[70];
  memset(title, 'a', sizeof(title));
  title[62] = (char)0xe2;
  title[63] = (char)0x82;
  title[64] = (char)0xac;
  title[65] = 0;
  ble_player_set_title(title);
  assert(ble_player_process(send_command, false));
  assert(sent_count == 1 && strlen(sent[0]) == strlen("BLE_CHAR_SET ") + 36 +
                                                   1 + 36 + 1 + 2 + 62 * 2);
  puts("BLE player tests passed");
}
