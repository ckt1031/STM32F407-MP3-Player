#include "test_support.h"

void setUp() { clear_observations(); }
void tearDown() {}

static void test_failed_server_creation_rejects_commands_and_requires_reset() {
  BLEDevice::allowServer = false;
  expect_reply("BLE_INIT Failure", "ERROR BLE_INIT");
  TEST_ASSERT_TRUE(BLEDevice::getInitialized());
  expect_reply("SYSTEM_STATUS", "OK SYSTEM_STATUS 0000ABCD 0 FAILED");
  expect_reply("BLE_SERVICE_ADD A001", "ERROR BLE_NOT_INITIALIZED");
  expect_reply("BLE_CHAR_ADD A001 B001 READ", "ERROR BLE_NOT_INITIALIZED");
  expect_reply("BLE_START", "ERROR BLE_START");
  BLEDevice::allowServer = true;
  expect_reply("BLE_INIT Retry", "ERROR BLE_INIT");
  expect_reply("SYSTEM_STATUS", "OK SYSTEM_STATUS 0000ABCD 0 FAILED");
  TEST_ASSERT_EQUAL_UINT(0, BLEDevice::advertising.starts);
  TEST_ASSERT_TRUE(BLEDevice::server.services.empty());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_failed_server_creation_rejects_commands_and_requires_reset);
  return UNITY_END();
}
