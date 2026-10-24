#include "test_support.h"

void setUp() { initialize_value_fixture(); }
void tearDown() {}

static void test_binary_hex_and_equivalent_uuid_lookup() {
  expect_reply(
      "BLE_CHAR_SET 0000a001-0000-1000-8000-00805f9b34fb b001 000aAfFF",
      "OK BLE_CHAR_SET");
  const uint8_t expected[] = {0x00, 0x0a, 0xaf, 0xff};
  auto &characteristic = first_characteristic();
  TEST_ASSERT_EQUAL_UINT(sizeof(expected), characteristic.value.length());
  TEST_ASSERT_EQUAL_MEMORY(expected, characteristic.value.data(),
                           sizeof(expected));
  TEST_ASSERT_EQUAL_UINT(0, characteristic.notifications);
  TEST_ASSERT_TRUE(Serial1.writes.empty());
}

static void test_invalid_hex_preserves_the_entire_previous_value() {
  for (const char *hex :
       {"", "0", "123", "0x64", "GG", "64 00", "641G", "64zz", "-1"}) {
    TEST_ASSERT_EQUAL_STRING("ERROR INVALID_HEX",
                             ble_char_set("A001", "B001", hex));
    TEST_ASSERT_EQUAL_UINT(1, first_characteristic().value.length());
    TEST_ASSERT_EQUAL_UINT8(100, first_characteristic().value[0]);
  }
}

static void test_set_value_boundaries() {
  TEST_ASSERT_EQUAL_STRING("OK BLE_CHAR_SET",
                           ble_char_set("A001", "B001", "00"));
  TEST_ASSERT_EQUAL_UINT(1, first_characteristic().value.length());
  TEST_ASSERT_EQUAL_UINT8(0, first_characteristic().value[0]);
  String maximum(1024, 'F');
  TEST_ASSERT_EQUAL_STRING("OK BLE_CHAR_SET",
                           ble_char_set("A001", "B001", maximum));
  TEST_ASSERT_EQUAL_UINT(512, first_characteristic().value.length());
  String oversized(1026, 'A');
  TEST_ASSERT_EQUAL_STRING("ERROR VALUE_TOO_LONG",
                           ble_char_set("A001", "B001", oversized));
  TEST_ASSERT_EQUAL_UINT(512, first_characteristic().value.length());
  for (unsigned char byte : first_characteristic().value) {
    TEST_ASSERT_EQUAL_HEX8(0xff, byte);
  }
}

static void test_lookup_errors_and_notify_before_start() {
  expect_reply("BLE_CHAR_SET zzzz B001 00", "ERROR INVALID_UUID");
  expect_reply("BLE_CHAR_SET A001 zzzz 00", "ERROR INVALID_UUID");
  expect_reply("BLE_CHAR_SET A999 B001 00", "ERROR SERVICE_NOT_FOUND");
  expect_reply("BLE_CHAR_SET A001 B999 00", "ERROR CHARACTERISTIC_NOT_FOUND");
  expect_reply("BLE_CHAR_NOTIFY zzzz B001", "ERROR INVALID_UUID");
  expect_reply("BLE_CHAR_NOTIFY A001 zzzz", "ERROR INVALID_UUID");
  expect_reply("BLE_CHAR_NOTIFY A999 B001", "ERROR SERVICE_NOT_FOUND");
  expect_reply("BLE_CHAR_NOTIFY A001 B999", "ERROR CHARACTERISTIC_NOT_FOUND");
  expect_reply("BLE_CHAR_NOTIFY A001 B001", "ERROR BLE_NOT_STARTED");
  TEST_ASSERT_EQUAL_UINT(0, first_characteristic().notifications);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_binary_hex_and_equivalent_uuid_lookup);
  RUN_TEST(test_invalid_hex_preserves_the_entire_previous_value);
  RUN_TEST(test_set_value_boundaries);
  RUN_TEST(test_lookup_errors_and_notify_before_start);
  return UNITY_END();
}
