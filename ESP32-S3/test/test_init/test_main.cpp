#include "test_support.h"

void setUp() { clear_observations(); }
void tearDown() {}

static void test_name_limits_initialization_failure_and_single_init() {
  TEST_ASSERT_FALSE(ble_init(""));
  TEST_ASSERT_FALSE(ble_init(String(21, 'A')));
  TEST_ASSERT_FALSE(BLEDevice::getInitialized());
  BLEDevice::allowInit = false;
  expect_reply("BLE_INIT Retry", "ERROR BLE_INIT");
  TEST_ASSERT_FALSE(BLEDevice::getInitialized());
  BLEDevice::allowInit = true;
  expect_reply(String("BLE_INIT   ") + String(20, 'A') + "   ", "OK BLE_INIT");
  TEST_ASSERT_EQUAL_UINT(20, BLEDevice::name.length());
  TEST_ASSERT_TRUE(BLEDevice::advertising.scanResponse);
  TEST_ASSERT_NOT_NULL(BLEDevice::server.callbacks);
  TEST_ASSERT_EQUAL_UINT(0, BLEDevice::server.starts);
  TEST_ASSERT_EQUAL_UINT(0, BLEDevice::advertising.starts);
  expect_reply("BLE_INIT Other", "ERROR BLE_INIT");
  TEST_ASSERT_EQUAL_STRING(String(20, 'A').c_str(), BLEDevice::name.c_str());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_name_limits_initialization_failure_and_single_init);
  return UNITY_END();
}
