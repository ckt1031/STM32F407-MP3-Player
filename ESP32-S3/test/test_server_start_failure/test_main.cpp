#include "test_support.h"

void setUp() { clear_observations(); }
void tearDown() {}

static void test_failed_server_start_is_not_retried_or_advertised() {
  expect_reply("BLE_INIT Failure", "OK BLE_INIT");
  expect_reply("BLE_SERVICE_ADD A001", "OK BLE_SERVICE_ADD");
  BLEDevice::server.allowStart = false;
  expect_reply("BLE_START", "ERROR BLE_START");
  expect_reply("SYSTEM_STATUS", "OK SYSTEM_STATUS 0000ABCD 0 FAILED");
  BLEDevice::server.allowStart = true;
  expect_reply("BLE_START", "ERROR BLE_START");
  TEST_ASSERT_EQUAL_UINT(1, first_service().starts);
  TEST_ASSERT_EQUAL_UINT(1, BLEDevice::server.starts);
  TEST_ASSERT_EQUAL_UINT(0, BLEDevice::advertising.starts);
  expect_reply("BLE_SERVICE_ADD A002", "ERROR BLE_CONFIG_LOCKED");
  expect_reply("BLE_CHAR_ADD A001 B001 READ", "ERROR BLE_CONFIG_LOCKED");
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_failed_server_start_is_not_retried_or_advertised);
  return UNITY_END();
}
