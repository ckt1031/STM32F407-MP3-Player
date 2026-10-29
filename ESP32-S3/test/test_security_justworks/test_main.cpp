#include "test_support.h"
void setUp() {}
void tearDown() {}
static void test_just_works_security() {
  expect_reply("BLE_INIT Secure", "OK BLE_INIT");
  expect_reply("BLE_SECURITY JUST_WORKS", "OK BLE_SECURITY");
  TEST_ASSERT_TRUE(BLESecurity::bonding);
  TEST_ASSERT_FALSE(BLESecurity::mitm);
  TEST_ASSERT_TRUE(BLESecurity::sc);
  TEST_ASSERT_EQUAL_UINT(ESP_IO_CAP_NONE, BLESecurity::capability);
  expect_reply("BLE_SERVICE_ADD A001", "OK BLE_SERVICE_ADD");
  expect_reply("BLE_CHAR_ADD A001 B001 READ,WRITE", "OK BLE_CHAR_ADD");
  auto &ch = first_characteristic();
#if defined(CONFIG_BLUEDROID_ENABLED)
  TEST_ASSERT_EQUAL_UINT(ESP_GATT_PERM_READ_ENCRYPTED | ESP_GATT_PERM_WRITE_ENCRYPTED, ch.permissions);
  expect_reply("BLE_CHAR_ADD A001 B002 NOTIFY", "ERROR SECURE_NOTIFY_UNSUPPORTED");
#else
  TEST_ASSERT_BITS_HIGH(BLECharacteristic::PROPERTY_READ_ENC | BLECharacteristic::PROPERTY_WRITE_ENC, ch.properties);
  expect_reply("BLE_CHAR_ADD A001 B002 NOTIFY", "OK BLE_CHAR_ADD");
  TEST_ASSERT_BITS_HIGH(BLECharacteristic::PROPERTY_READ_ENC, first_service().characteristics[1]->properties);
#endif
}
int main() { UNITY_BEGIN(); RUN_TEST(test_just_works_security); return UNITY_END(); }
