#include "audio/audio.h"
#include "ble/ble_player.h"
#include "cmsis_os2.h"
#include "unity.h"
#include <stdint.h>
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
  TEST_ASSERT_TRUE(count * size <= sizeof(q->data));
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

void setUp(void) {
  queue_count = 0U;
  memset(queues, 0, sizeof(queues));
  TEST_ASSERT_TRUE(ble_player_init());
  ble_player_reset();
  TEST_ASSERT_BITS_HIGH(BLE_PLAYER_STATUS_CHANGED, ble_player_process());
}
void tearDown(void) {}

static void test_rejects_empty_malformed_and_out_of_range_writes(void) {
  ble_player_write(NULL, 0);
  write_command(0, 0, 0, 0, 1);
  write_command(5, 0, 0, 0, 1);
  write_command(1, 0, 0, 0, 2);
  write_command(0x10, (uint8_t)(AUDIO_MAX_VOLUME + 1U), 0, 0, 2);
  write_command(0x11, 3, 0, 0, 2);
  write_command(0x12, 13, 0, 0, 4);
  write_command(0x12, 0, 0, 0, 3);
  write_command(0x13, 6, 0, 0, 2);
  write_command(0x13, 0, 0, 0, 1);

  ble_player_command_t request;
  TEST_ASSERT_TRUE(!ble_player_take_command(&request));
}

static void test_queues_valid_wire_commands(void) {
  ble_player_command_t request;
  write_command(1, 0, 0, 0, 1);
  write_command(0x10, AUDIO_MAX_VOLUME, 0, 0, 2);
  write_command(0x12, 0xF4, 0, 12, 4);
  write_command(0x13, 2, 0, 0, 2);
  TEST_ASSERT_TRUE(ble_player_take_command(&request) && request.opcode == 1);
  TEST_ASSERT_TRUE(ble_player_take_command(&request) && request.opcode == 0x10 &&
         request.value[0] == AUDIO_MAX_VOLUME);
  TEST_ASSERT_TRUE(ble_player_take_command(&request) && request.opcode == 0x12 &&
         request.value[0] == 0xF4 && request.value[2] == 12);
  TEST_ASSERT_TRUE(ble_player_take_command(&request) && request.opcode == 0x13 &&
         request.value[0] == 2);
  write_command(0x13, 3, 0, 0, 2);
  TEST_ASSERT_TRUE(ble_player_take_command(&request) && request.opcode == 0x13 &&
         request.value[0] == 3);
  write_command(0x13, 5, 0, 0, 2);
  TEST_ASSERT_TRUE(ble_player_take_command(&request) && request.opcode == 0x13 &&
         request.value[0] == 5);
  write_command(0x13, 6, 0, 0, 2);
  TEST_ASSERT_TRUE(!ble_player_take_command(&request));
}

static void test_full_queue_drops_extra_command(void) {
  ble_player_command_t request;
  /* The queue holds eight commands; the ninth is dropped. */
  for (int i = 0; i < 9; ++i)
    write_command(4, 0, 0, 0, 1);
  for (int i = 0; i < 8; ++i)
    TEST_ASSERT_TRUE(ble_player_take_command(&request));
  TEST_ASSERT_TRUE(!ble_player_take_command(&request));
}

static void test_status_serialization_and_reset(void) {
  ble_player_reset();
  TEST_ASSERT_TRUE(ble_player_process() & BLE_PLAYER_STATUS_CHANGED);
  uint8_t status[BLE_PLAYER_STATUS_LENGTH];
  ble_player_status(status);
  const uint8_t expected[] = {1, 50, 1, 0xFD, 0, 3, 2};
  TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, status, sizeof(status));
  TEST_ASSERT_TRUE(ble_player_process() == 0);

  ble_player_reset();
  TEST_ASSERT_TRUE(ble_player_process() & BLE_PLAYER_STATUS_CHANGED);
}

static void test_title_queue_returns_latest_value(void) {
  ble_player_set_title("Old");
  ble_player_set_title("New");
  TEST_ASSERT_TRUE(ble_player_process() == BLE_PLAYER_TRACK_CHANGED);
  uint8_t track[BLE_PLAYER_TITLE_SIZE + 1];
  uint16_t length = ble_player_track(track);
  TEST_ASSERT_TRUE(length == 4 && track[0] == 1 && memcmp(&track[1], "New", 3) == 0);
}

static void test_title_truncation_keeps_utf8_boundary(void) {
  uint8_t track[BLE_PLAYER_TITLE_SIZE + 1];
  /* A UTF-8 sequence that does not fit is dropped as a whole. */
  char title[70];
  memset(title, 'a', sizeof(title));
  title[62] = (char)0xE2;
  title[63] = (char)0x82;
  title[64] = (char)0xAC;
  title[65] = '\0';
  ble_player_set_title(title);
  TEST_ASSERT_TRUE(ble_player_process() == BLE_PLAYER_TRACK_CHANGED);
  uint16_t length = ble_player_track(track);
  TEST_ASSERT_TRUE(length == 63 && track[0] == 1);
  TEST_ASSERT_EQUAL_MEMORY(title, &track[1], 62);
}

static void test_empty_title_clears_selection(void) {
  ble_player_set_title("Track");
  TEST_ASSERT_BITS_HIGH(BLE_PLAYER_TRACK_CHANGED, ble_player_process());
  ble_player_set_title("");
  TEST_ASSERT_BITS_HIGH(BLE_PLAYER_TRACK_CHANGED, ble_player_process());

  uint8_t track[BLE_PLAYER_TITLE_SIZE + 1U];
  TEST_ASSERT_EQUAL_UINT16(1U, ble_player_track(track));
  TEST_ASSERT_EQUAL_UINT8(0U, track[0]);
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_rejects_empty_malformed_and_out_of_range_writes);
  RUN_TEST(test_queues_valid_wire_commands);
  RUN_TEST(test_full_queue_drops_extra_command);
  RUN_TEST(test_status_serialization_and_reset);
  RUN_TEST(test_title_queue_returns_latest_value);
  RUN_TEST(test_title_truncation_keeps_utf8_boundary);
  RUN_TEST(test_empty_title_clears_selection);
  return UNITY_END();
}
