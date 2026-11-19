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
audio_speed_t audio_get_speed(void) { return AUDIO_SPEED_1_25X; }

static void write_command(uint8_t opcode, uint8_t a, uint8_t b, uint8_t c,
                          size_t length) {
  const uint8_t value[] = {opcode, a, b, c};
  ble_player_write(value, length);
}

int main(void) {
  assert(ble_player_init());
  ble_player_write(NULL, 0);
  write_command(0, 0, 0, 0, 1);
  write_command(5, 0, 0, 0, 1);
  write_command(1, 0, 0, 0, 2);
  write_command(0x10, 101, 0, 0, 2);
  write_command(0x11, 3, 0, 0, 2);
  write_command(0x12, 13, 0, 0, 4);
  write_command(0x12, 0, 0, 0, 3);
  write_command(0x13, 6, 0, 0, 2);
  write_command(0x13, 0, 0, 0, 1);

  ble_player_command_t request;
  assert(!ble_player_take_command(&request));
  write_command(1, 0, 0, 0, 1);
  write_command(0x10, 100, 0, 0, 2);
  write_command(0x12, 0xF4, 0, 12, 4);
  write_command(0x13, 2, 0, 0, 2);
  assert(ble_player_take_command(&request) && request.opcode == 1);
  assert(ble_player_take_command(&request) && request.opcode == 0x10 &&
         request.value[0] == 100);
  assert(ble_player_take_command(&request) && request.opcode == 0x12 &&
         request.value[0] == 0xF4 && request.value[2] == 12);
  assert(ble_player_take_command(&request) && request.opcode == 0x13 &&
         request.value[0] == 2);
  write_command(0x13, 3, 0, 0, 2);
  assert(ble_player_take_command(&request) && request.opcode == 0x13 &&
         request.value[0] == 3);
  write_command(0x13, 5, 0, 0, 2);
  assert(ble_player_take_command(&request) && request.opcode == 0x13 &&
         request.value[0] == 5);
  write_command(0x13, 6, 0, 0, 2);
  assert(!ble_player_take_command(&request));

  /* The queue holds eight commands; the ninth is dropped. */
  for (int i = 0; i < 9; ++i)
    write_command(4, 0, 0, 0, 1);
  for (int i = 0; i < 8; ++i)
    assert(ble_player_take_command(&request));
  assert(!ble_player_take_command(&request));

  assert(ble_player_process() & BLE_PLAYER_STATUS_CHANGED);
  uint8_t status[BLE_PLAYER_STATUS_LENGTH];
  ble_player_status(status);
  const uint8_t expected[] = {1, 50, 1, 0xFD, 0, 3, 2};
  assert(memcmp(status, expected, sizeof(status)) == 0);
  assert(ble_player_process() == 0);

  ble_player_set_title("Old");
  ble_player_set_title("New");
  assert(ble_player_process() == BLE_PLAYER_TRACK_CHANGED);
  uint8_t track[BLE_PLAYER_TITLE_SIZE + 1];
  uint16_t length = ble_player_track(track);
  assert(length == 4 && track[0] == 1 && memcmp(&track[1], "New", 3) == 0);

  /* A UTF-8 sequence that does not fit is dropped as a whole. */
  char title[70];
  memset(title, 'a', sizeof(title));
  title[62] = (char)0xE2;
  title[63] = (char)0x82;
  title[64] = (char)0xAC;
  title[65] = '\0';
  ble_player_set_title(title);
  assert(ble_player_process() == BLE_PLAYER_TRACK_CHANGED);
  length = ble_player_track(track);
  assert(length == 63 && track[0] == 1);
  assert(memcmp(&track[1], title, 62) == 0);

  ble_player_reset();
  assert(ble_player_process() & BLE_PLAYER_STATUS_CHANGED);
  puts("BLE player tests passed");
}
