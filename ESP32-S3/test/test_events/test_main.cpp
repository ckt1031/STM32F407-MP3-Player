#include "test_support.h"

void setUp() {
  initialize_value_fixture();
  if (BLEDevice::server.services.size() == 1) {
    expect_reply("BLE_SERVICE_ADD A002", "OK BLE_SERVICE_ADD");
    expect_reply("BLE_CHAR_ADD A002 B001 WRITE", "OK BLE_CHAR_ADD");
  }
  clear_observations();
}
void tearDown() { String::failReserve = false; }

static void expect_phone_write(BLECharacteristic &characteristic,
                               const String &value, const String &line) {
  characteristic.value = value;
  TEST_ASSERT_NOT_NULL(characteristic.callbacks);
  size_t uartCalls = Serial1.writes.size();
  characteristic.callbacks->onWrite(&characteristic);
  TEST_ASSERT_EQUAL_UINT(uartCalls + 1, Serial1.writes.size());
  TEST_ASSERT_EQUAL_UINT(line.length(), Serial1.writes.back().length());
  TEST_ASSERT_EQUAL_UINT(line.length(), Serial.writes.back().length());
  TEST_ASSERT_EQUAL_STRING(line.c_str(), Serial1.writes.back().c_str());
  TEST_ASSERT_EQUAL_STRING(line.c_str(), Serial.writes.back().c_str());
  TEST_ASSERT_TRUE(value == characteristic.value);
}

static void test_phone_write_text_binary_empty_and_maximum_values() {
  auto &characteristic = first_characteristic();
  const String prefix = "BLE_WRITE 0000a001-0000-1000-8000-00805f9b34fb "
                        "0000b001-0000-1000-8000-00805f9b34fb ";
  expect_phone_write(characteristic, "PLAY", prefix + "504C4159\r\n");
  expect_phone_write(characteristic,
                     String(std::string("\x00\x0a\x0d\x80\xff", 5)),
                     prefix + "000A0D80FF\r\n");
  expect_phone_write(characteristic, "", prefix + "\r\n");
  expect_phone_write(characteristic, String(512, '\xff'),
                     prefix + String(1024, 'F') + "\r\n");
}

static void test_phone_write_uses_its_parent_service_and_set_emits_no_event() {
  auto &other = *BLEDevice::server.services.at(1)->characteristics.at(0);
  expect_phone_write(other, "STOP",
                     "BLE_WRITE 0000a002-0000-1000-8000-00805f9b34fb "
                     "0000b001-0000-1000-8000-00805f9b34fb 53544F50\r\n");
  clear_observations();
  expect_reply("BLE_CHAR_SET A001 B001 00", "OK BLE_CHAR_SET");
  TEST_ASSERT_TRUE(Serial1.writes.empty());
  TEST_ASSERT_EQUAL_UINT(1, Serial.writes.size());
  TEST_ASSERT_EQUAL_STRING("[Received]: BLE_CHAR_SET A001 B001 00\r\n",
                           Serial.writes.back().c_str());
}

static void
test_failed_event_reservation_sends_no_partial_line_and_can_recover() {
  auto &characteristic = first_characteristic();
  characteristic.value = "PLAY";
  String::failReserve = true;
  characteristic.callbacks->onWrite(&characteristic);
  TEST_ASSERT_EQUAL_UINT(1, Serial1.writes.size());
  TEST_ASSERT_EQUAL_STRING("BLE_WRITE_FAILED\r\n", Serial1.writes.back().c_str());
  TEST_ASSERT_EQUAL_UINT(1, Serial.writes.size());
  TEST_ASSERT_EQUAL_STRING("BLE_WRITE forwarding failed: out of memory.\r\n",
                           Serial.writes.back().c_str());
  String::failReserve = false;
  expect_phone_write(characteristic, "PLAY",
                     "BLE_WRITE 0000a001-0000-1000-8000-00805f9b34fb "
                     "0000b001-0000-1000-8000-00805f9b34fb 504C4159\r\n");
}

static void test_connection_events_are_forwarded() {
  TEST_ASSERT_NOT_NULL(BLEDevice::server.callbacks);
  BLEDevice::server.callbacks->onConnect(&BLEDevice::server);
  BLEDevice::server.callbacks->onDisconnect(&BLEDevice::server);
  TEST_ASSERT_EQUAL_UINT(2, Serial1.writes.size());
  TEST_ASSERT_EQUAL_STRING("BLE_CONNECTED\r\n", Serial1.writes.at(0).c_str());
  TEST_ASSERT_EQUAL_STRING("BLE_DISCONNECTED\r\n", Serial1.writes.at(1).c_str());
  TEST_ASSERT_EQUAL_UINT(2, Serial.writes.size());
  TEST_ASSERT_EQUAL_STRING("BLE_CONNECTED\r\n", Serial.writes.at(0).c_str());
  TEST_ASSERT_EQUAL_STRING("BLE_DISCONNECTED\r\n", Serial.writes.at(1).c_str());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_phone_write_text_binary_empty_and_maximum_values);
  RUN_TEST(test_phone_write_uses_its_parent_service_and_set_emits_no_event);
  RUN_TEST(test_failed_event_reservation_sends_no_partial_line_and_can_recover);
  RUN_TEST(test_connection_events_are_forwarded);
  return UNITY_END();
}
