#include "test_support.h"

void setUp() { clear_observations(); }
void tearDown() {}

static void test_capacity_duplicates_locking_and_restart() {
  expect_reply("BLE_INIT Capacity", "OK BLE_INIT");
  expect_reply("BLE_SERVICE_ADD A001 Music player", "OK BLE_SERVICE_ADD");
  TEST_ASSERT_EQUAL_STRING("BLE service A001: Music player\r\n", Serial.writes.back().c_str());
  for (const char *uuid : {"A002", "A003", "A004"}) {
    TEST_ASSERT_EQUAL_STRING("OK BLE_SERVICE_ADD", ble_service_add(uuid));
  }
  expect_reply("BLE_SERVICE_ADD A005", "ERROR SERVICE_LIMIT");
  expect_reply("BLE_CHAR_ADD A002 B002 READ Playback status", "OK BLE_CHAR_ADD");
  auto *named = BLEDevice::server.services[1]->getCharacteristic(BLEUUID("B002"));
  TEST_ASSERT_EQUAL_UINT(1, named->descriptions.size());
  TEST_ASSERT_EQUAL_STRING("Playback status", named->descriptions[0]->description.c_str());
  TEST_ASSERT_EQUAL_UINT(ESP_GATT_PERM_READ, named->descriptions[0]->permissions);
  TEST_ASSERT_EQUAL_STRING("ERROR NAME_TOO_LONG",
                           ble_char_add("A002", "B003", "READ", String(65, 'x')));
  TEST_ASSERT_EQUAL_STRING("ERROR NAME_TOO_LONG",
                           ble_service_add("A005", String(65, 'x')));
  const char *uuids[] = {"B001", "B002", "B003", "B004",
                         "B005", "B006", "B007", "B008"};
  for (const char *uuid : uuids) {
    TEST_ASSERT_EQUAL_STRING("OK BLE_CHAR_ADD",
                             ble_char_add("A001", uuid, "READ"));
  }
  expect_reply("BLE_CHAR_ADD A001 B009 READ", "ERROR CHARACTERISTIC_LIMIT");
  expect_reply("BLE_CHAR_ADD a001 b001 READ", "ERROR DUPLICATE_UUID");
  expect_reply("BLE_CHAR_ADD A002 B001 WRITE", "OK BLE_CHAR_ADD");
  TEST_ASSERT_EQUAL_UINT(4, BLEDevice::server.services.size());
  TEST_ASSERT_EQUAL_UINT(4, BLEDevice::advertising.advertisedUUIDs.size());
  for (size_t i = 0; i < 4; ++i) {
    TEST_ASSERT_EQUAL_UINT(33, BLEDevice::server.services[i]->handles);
    TEST_ASSERT_TRUE(BLEDevice::advertising.advertisedUUIDs[i].equals(
        BLEDevice::server.services[i]->getUUID()));
  }
  expect_reply("BLE_START", "OK BLE_START");
  expect_reply("BLE_SERVICE_ADD A005", "ERROR BLE_CONFIG_LOCKED");
  expect_reply("BLE_CHAR_ADD A002 B003 READ", "ERROR BLE_CONFIG_LOCKED");
  BLEDevice::server.connectedCount = 1;
  expect_reply("BLE_STOP", "OK BLE_STOP");
  TEST_ASSERT_EQUAL_UINT(1, BLEDevice::server.connectedCount);
  expect_reply("BLE_START", "OK BLE_START");
  TEST_ASSERT_EQUAL_UINT(1, BLEDevice::server.starts);
  TEST_ASSERT_EQUAL_UINT(2, BLEDevice::advertising.starts);
  for (const auto &service : BLEDevice::server.services) {
    TEST_ASSERT_EQUAL_UINT(1, service->starts);
  }
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_capacity_duplicates_locking_and_restart);
  return UNITY_END();
}
