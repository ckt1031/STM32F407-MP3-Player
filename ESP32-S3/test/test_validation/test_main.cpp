#include "test_support.h"

void setUp() {
  if (!BLEDevice::getInitialized()) {
    expect_reply("BLE_INIT A", "OK BLE_INIT");
    expect_reply("BLE_SERVICE_ADD A001", "OK BLE_SERVICE_ADD");
  }
  clear_observations();
}
void tearDown() {}

static void test_invalid_uuid_lengths_characters_and_separators() {
  for (size_t length = 0; length <= 40; ++length) {
    if (length != 4 && length != 8) {
      TEST_ASSERT_EQUAL_STRING("ERROR INVALID_UUID",
                               ble_service_add(String(length, 'A')));
    }
  }
  for (const char *uuid :
       {"GGGG", "12_4", "1234567Z", "12345678_90ab-cdef-1234-567890abcdef",
        "12345678-90ab-cdef-1234-567890abcdeg"}) {
    TEST_ASSERT_EQUAL_STRING("ERROR INVALID_UUID", ble_service_add(uuid));
    TEST_ASSERT_EQUAL_STRING("ERROR INVALID_UUID",
                             ble_char_add("A001", uuid, "READ"));
  }
}

static void test_all_supported_uuid_formats_and_equivalent_duplicates() {
  expect_reply("BLE_SERVICE_ADD aBcD", "OK BLE_SERVICE_ADD");
  expect_reply("BLE_SERVICE_ADD 1234AbCd", "OK BLE_SERVICE_ADD");
  expect_reply("BLE_SERVICE_ADD 12345678-90aB-CDEF-1234-567890abcdef",
               "OK BLE_SERVICE_ADD");
  expect_reply("BLE_SERVICE_ADD ABCD", "ERROR DUPLICATE_UUID");
  expect_reply("BLE_SERVICE_ADD 0000abcd-0000-1000-8000-00805f9b34fb",
               "ERROR DUPLICATE_UUID");
}

static void test_invalid_properties_never_create_characteristics() {
  size_t count = first_service().characteristics.size();
  for (const char *properties :
       {"", "read", "WRITE_NR", "READ,", ",READ", "READ,,WRITE", "READ,READ",
        "READ, WRITE", "READ junk"}) {
    TEST_ASSERT_EQUAL_STRING("ERROR INVALID_PROPERTIES",
                             ble_char_add("A001", "B001", properties));
  }
  TEST_ASSERT_EQUAL_UINT(count, first_service().characteristics.size());
}

static void test_property_combinations_map_to_backend_flags() {
  const uint32_t r = BLECharacteristic::PROPERTY_READ;
  const uint32_t w = BLECharacteristic::PROPERTY_WRITE;
  const uint32_t n = BLECharacteristic::PROPERTY_NOTIFY;
  const char *texts[] = {
      "READ",        "WRITE",        "NOTIFY",           "READ,WRITE",
      "READ,NOTIFY", "WRITE,NOTIFY", "NOTIFY,WRITE,READ"};
  const char *uuids[] = {"B001", "B002", "B003", "B004",
                         "B005", "B006", "B007"};
  const uint32_t masks[] = {r, w, n, r | w, r | n, w | n, r | w | n};
  for (size_t i = 0; i < 7; ++i) {
    TEST_ASSERT_EQUAL_STRING("OK BLE_CHAR_ADD",
                             ble_char_add("A001", uuids[i], texts[i]));
    auto &characteristic = *first_service().characteristics.at(i);
    TEST_ASSERT_EQUAL_UINT32(masks[i], characteristic.properties);
    TEST_ASSERT_NOT_NULL(characteristic.callbacks);
#if defined(CONFIG_BLUEDROID_ENABLED)
    uint16_t permissions = (masks[i] & r ? ESP_GATT_PERM_READ : 0) |
                           (masks[i] & w ? ESP_GATT_PERM_WRITE : 0);
    TEST_ASSERT_TRUE(characteristic.permissionsSet);
    TEST_ASSERT_EQUAL_UINT16(permissions, characteristic.permissions);
    TEST_ASSERT_EQUAL_UINT(masks[i] & n ? 1 : 0,
                           characteristic.descriptors.size());
#else
    TEST_ASSERT_FALSE(characteristic.permissionsSet);
    TEST_ASSERT_TRUE(characteristic.descriptors.empty());
#endif
  }
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_invalid_uuid_lengths_characters_and_separators);
  RUN_TEST(test_all_supported_uuid_formats_and_equivalent_duplicates);
  RUN_TEST(test_invalid_properties_never_create_characteristics);
  RUN_TEST(test_property_combinations_map_to_backend_flags);
  return UNITY_END();
}
