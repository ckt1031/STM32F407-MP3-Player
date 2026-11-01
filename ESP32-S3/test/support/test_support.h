#pragma once

#include "BLEDevice.h"
#include "ble.h"
#include "commands.h"
#include <unity.h>

inline void expect_reply(const String &command, const char *reply) {
  TEST_ASSERT_EQUAL_STRING_MESSAGE(reply, commands_handle(command),
                                   command.c_str());
}

inline void clear_observations() {
  Serial.writes.clear();
  Serial1.writes.clear();
  ledWrites.clear();
  String::failReserve = false;
  fakeMillis = 0;
}

inline BLEService &first_service() { return *BLEDevice::server.services.at(0); }

inline BLECharacteristic &first_characteristic() {
  return *first_service().characteristics.at(0);
}

// A shared, immutable database for suites that only change characteristic
// values.
inline void initialize_value_fixture() {
  if (!BLEDevice::getInitialized()) {
    expect_reply("BLE_INIT Test Device", "OK BLE_INIT");
    expect_reply("BLE_SERVICE_ADD A001", "OK BLE_SERVICE_ADD");
    expect_reply("BLE_CHAR_ADD A001 B001 READ,WRITE,NOTIFY", "OK BLE_CHAR_ADD");
    expect_reply("BLE_CHAR_ADD A001 B002 WRITE", "OK BLE_CHAR_ADD");
  }
  expect_reply("BLE_CHAR_SET A001 B001 64", "OK BLE_CHAR_SET");
  first_characteristic().notifications = 0;
  BLEDevice::server.connectedCount = 0;
  clear_observations();
}
