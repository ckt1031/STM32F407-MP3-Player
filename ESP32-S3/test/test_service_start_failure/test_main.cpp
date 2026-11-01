#include "test_support.h"

void setUp() { clear_observations(); }
void tearDown() {}

static void test_partial_service_start_locks_configuration_until_reset() {
  expect_reply("BLE_INIT Failure", "OK BLE_INIT");
  for (const char *uuid : {"A001", "A002", "A003"}) {
    TEST_ASSERT_EQUAL_STRING("OK BLE_SERVICE_ADD", ble_service_add(uuid));
  }
  BLEDevice::server.services[1]->allowStart = false;
  expect_reply("BLE_START", "ERROR BLE_START");
  expect_reply("SYSTEM_STATUS", "OK SYSTEM_STATUS 0000ABCD 0 FAILED");
  TEST_ASSERT_EQUAL_UINT(1, first_service().starts);
  TEST_ASSERT_EQUAL_UINT(1, BLEDevice::server.services[1]->starts);
  TEST_ASSERT_EQUAL_UINT(0, BLEDevice::server.services[2]->starts);
  TEST_ASSERT_EQUAL_UINT(0, BLEDevice::server.starts);
  TEST_ASSERT_EQUAL_UINT(0, BLEDevice::advertising.starts);
  BLEDevice::server.services[1]->allowStart = true;
  expect_reply("BLE_START", "ERROR BLE_START");
  TEST_ASSERT_EQUAL_UINT(1, first_service().starts);
  TEST_ASSERT_EQUAL_UINT(1, BLEDevice::server.services[1]->starts);
  TEST_ASSERT_EQUAL_UINT(0, BLEDevice::server.services[2]->starts);
  expect_reply("BLE_SERVICE_ADD A004", "ERROR BLE_CONFIG_LOCKED");
  expect_reply("BLE_CHAR_ADD A001 B001 READ", "ERROR BLE_CONFIG_LOCKED");
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_partial_service_start_locks_configuration_until_reset);
  return UNITY_END();
}
