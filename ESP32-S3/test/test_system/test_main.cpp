#include "test_support.h"

void setUp() { clear_observations(); }
void tearDown() {}

static void test_status_format_and_boot_id_stability() {
  fakeMillis = 0;
  TEST_ASSERT_EQUAL_STRING("OK SYSTEM_STATUS 0000ABCD 0 UNINIT",
                           commands_handle("SYSTEM_STATUS"));
  fakeMillis = 4294967295UL;
  TEST_ASSERT_EQUAL_STRING(
      "OK SYSTEM_STATUS 0000ABCD 4294967295 UNINIT",
      commands_handle("SYSTEM_STATUS"));
  fakeMillis = 42;
  TEST_ASSERT_EQUAL_STRING("OK SYSTEM_STATUS 0000ABCD 42 UNINIT",
                           commands_handle("SYSTEM_STATUS"));

  // Status checks are intentionally silent on USB and do not touch BLE.
  TEST_ASSERT_TRUE(Serial.writes.empty());
  TEST_ASSERT_TRUE(Serial1.writes.empty());
  TEST_ASSERT_FALSE(BLEDevice::getInitialized());
}

static void test_sync_provides_a_framing_boundary() {
  TEST_ASSERT_EQUAL_STRING("\r\nOK SYNC", commands_handle("SYNC"));
  TEST_ASSERT_TRUE(Serial.writes.empty());
  expect_reply("SYNC extra", "ERROR UNKNOWN_COMMAND");
}

static void test_status_rejects_arguments() {
  expect_reply("SYSTEM_STATUS extra", "ERROR UNKNOWN_COMMAND");
}

static void test_status_tracks_ble_lifecycle() {
  expect_reply("BLE_INIT Test Device", "OK BLE_INIT");
  fakeMillis = 100;
  expect_reply("SYSTEM_STATUS", "OK SYSTEM_STATUS 0000ABCD 100 READY");

  expect_reply("BLE_SERVICE_ADD A001", "OK BLE_SERVICE_ADD");
  fakeMillis = 200;
  expect_reply("SYSTEM_STATUS", "OK SYSTEM_STATUS 0000ABCD 200 READY");

  expect_reply("BLE_START", "OK BLE_START");
  fakeMillis = 300;
  expect_reply("SYSTEM_STATUS", "OK SYSTEM_STATUS 0000ABCD 300 ADVERTISING");

  BLEDevice::server.connectedCount = 1;
  expect_reply("SYSTEM_STATUS", "OK SYSTEM_STATUS 0000ABCD 300 CONNECTED");

  // The stack decrements the connection count before invoking the callback.
  BLEDevice::server.connectedCount = 0;
  BLEDevice::server.callbacks->onDisconnect(&BLEDevice::server);
  fakeMillis = 400;
  expect_reply("SYSTEM_STATUS", "OK SYSTEM_STATUS 0000ABCD 400 STOPPED");

  expect_reply("BLE_START", "OK BLE_START");
  expect_reply("SYSTEM_STATUS", "OK SYSTEM_STATUS 0000ABCD 400 ADVERTISING");

  expect_reply("BLE_STOP", "OK BLE_STOP");
  expect_reply("SYSTEM_STATUS", "OK SYSTEM_STATUS 0000ABCD 400 STOPPED");
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_status_format_and_boot_id_stability);
  RUN_TEST(test_sync_provides_a_framing_boundary);
  RUN_TEST(test_status_rejects_arguments);
  RUN_TEST(test_status_tracks_ble_lifecycle);
  return UNITY_END();
}
