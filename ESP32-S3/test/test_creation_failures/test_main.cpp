#include "test_support.h"

void setUp() { clear_observations(); }
void tearDown() {}

static void test_creation_failures_preserve_slots_and_advertising_can_retry() {
  expect_reply("BLE_INIT Failures", "OK BLE_INIT");
  BLEDevice::server.allowService = false;
  expect_reply("BLE_SERVICE_ADD A001", "ERROR BLE_SERVICE_ADD");
  TEST_ASSERT_TRUE(BLEDevice::advertising.advertisedUUIDs.empty());
  BLEDevice::server.allowService = true;
  for (const char *uuid : {"A001", "A002", "A003", "A004"}) {
    TEST_ASSERT_EQUAL_STRING("OK BLE_SERVICE_ADD", ble_service_add(uuid));
  }
  first_service().allowCharacteristic = false;
  expect_reply("BLE_CHAR_ADD A001 B001 READ", "ERROR BLE_CHAR_ADD");
  first_service().allowCharacteristic = true;
  for (const char *uuid :
       {"B001", "B002", "B003", "B004", "B005", "B006", "B007", "B008"}) {
    TEST_ASSERT_EQUAL_STRING("OK BLE_CHAR_ADD",
                             ble_char_add("A001", uuid, "READ"));
  }
  expect_reply("BLE_CHAR_ADD A001 B009 READ", "ERROR CHARACTERISTIC_LIMIT");

  BLEDevice::advertising.allowStart = false;
  expect_reply("BLE_START", "ERROR BLE_START");
  expect_reply("SYSTEM_STATUS", "OK SYSTEM_STATUS 0000ABCD 0 STOPPED");
  BLEDevice::advertising.allowStart = true;
  expect_reply("BLE_START", "OK BLE_START");
  expect_reply("SYSTEM_STATUS", "OK SYSTEM_STATUS 0000ABCD 0 ADVERTISING");
  TEST_ASSERT_EQUAL_UINT(1, BLEDevice::server.starts);
  TEST_ASSERT_EQUAL_UINT(2, BLEDevice::advertising.starts);
  for (const auto &service : BLEDevice::server.services) {
    TEST_ASSERT_EQUAL_UINT(1, service->starts);
  }
  BLEDevice::advertising.allowStop = false;
  expect_reply("BLE_STOP", "ERROR BLE_STOP");
  BLEDevice::advertising.allowStop = true;
  expect_reply("BLE_STOP", "OK BLE_STOP");
  expect_reply("SYSTEM_STATUS", "OK SYSTEM_STATUS 0000ABCD 0 STOPPED");
  expect_reply("BLE_START", "OK BLE_START");
  expect_reply("SYSTEM_STATUS", "OK SYSTEM_STATUS 0000ABCD 0 ADVERTISING");
  TEST_ASSERT_EQUAL_UINT(1, BLEDevice::server.starts);
  expect_reply("BLE_SERVICE_ADD A005", "ERROR BLE_CONFIG_LOCKED");
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_creation_failures_preserve_slots_and_advertising_can_retry);
  return UNITY_END();
}
