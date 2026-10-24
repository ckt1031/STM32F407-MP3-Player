#include "test_support.h"

void setUp() {
  initialize_value_fixture();
  expect_reply("BLE_START", "OK BLE_START");
}
void tearDown() {}

static void test_notify_requires_property_and_connection() {
  expect_reply("BLE_CHAR_NOTIFY A001 B002", "ERROR NOTIFY_NOT_SUPPORTED");
  expect_reply("BLE_CHAR_NOTIFY A001 B001", "ERROR BLE_NOT_CONNECTED");
  TEST_ASSERT_EQUAL_UINT(0, first_characteristic().notifications);
  BLEDevice::server.connectedCount = 1;
  expect_reply("BLE_CHAR_NOTIFY A001 B001", "OK BLE_CHAR_NOTIFY");
  TEST_ASSERT_EQUAL_UINT(1, first_characteristic().notifications);
  BLEDevice::server.connectedCount = 0;
  expect_reply("BLE_CHAR_NOTIFY A001 B001", "ERROR BLE_NOT_CONNECTED");
  TEST_ASSERT_EQUAL_UINT(1, first_characteristic().notifications);
}

static void test_notification_limit_and_no_implicit_notify_from_set() {
  BLEDevice::server.connectedCount = 1;
  TEST_ASSERT_EQUAL_STRING("OK BLE_CHAR_SET",
                           ble_char_set("A001", "B001", String(40, 'A')));
  TEST_ASSERT_EQUAL_UINT(0, first_characteristic().notifications);
  expect_reply("BLE_CHAR_NOTIFY A001 B001", "OK BLE_CHAR_NOTIFY");
  TEST_ASSERT_EQUAL_STRING("OK BLE_CHAR_SET",
                           ble_char_set("A001", "B001", String(42, 'A')));
  expect_reply("BLE_CHAR_NOTIFY A001 B001", "ERROR VALUE_TOO_LONG");
  TEST_ASSERT_EQUAL_UINT(1, first_characteristic().notifications);
}

static void test_stopping_advertising_keeps_existing_connection_usable() {
  BLEDevice::server.connectedCount = 1;
  expect_reply("BLE_STOP", "OK BLE_STOP");
  expect_reply("BLE_CHAR_SET A001 B001 00", "OK BLE_CHAR_SET");
  expect_reply("BLE_CHAR_NOTIFY A001 B001", "OK BLE_CHAR_NOTIFY");
  TEST_ASSERT_EQUAL_UINT(1, first_characteristic().notifications);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_notify_requires_property_and_connection);
  RUN_TEST(test_notification_limit_and_no_implicit_notify_from_set);
  RUN_TEST(test_stopping_advertising_keeps_existing_connection_usable);
  return UNITY_END();
}
