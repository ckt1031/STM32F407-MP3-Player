#include "test_support.h"

void setUp() { clear_observations(); }
void tearDown() {}

static void test_service_start_failure_reports_failed() {
  expect_reply("BLE_INIT Failure Device", "OK BLE_INIT");
  expect_reply("BLE_SERVICE_ADD A001", "OK BLE_SERVICE_ADD");
  first_service().allowStart = false;
  expect_reply("BLE_START", "ERROR BLE_START");
  expect_reply("SYSTEM_STATUS", "OK SYSTEM_STATUS 0000ABCD 0 FAILED");

  // Configuration stays locked until the ESP32 is reset.
  expect_reply("BLE_START", "ERROR BLE_START");
  expect_reply("SYSTEM_STATUS", "OK SYSTEM_STATUS 0000ABCD 0 FAILED");
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_service_start_failure_reports_failed);
  return UNITY_END();
}
