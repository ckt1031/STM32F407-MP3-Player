#include "test_support.h"

void setUp() {}
void tearDown() {}

static void test_passkey_security() {
  expect_reply("BLE_SECURITY JUST_WORKS", "ERROR BLE_NOT_INITIALIZED");
  expect_reply("BLE_INIT Secure", "OK BLE_INIT");
  expect_reply("BLE_SECURITY PASSKEY 12345", "ERROR BLE_SECURITY");
  expect_reply("BLE_SECURITY PASSKEY 12x456", "ERROR BLE_SECURITY");
  expect_reply("BLE_SECURITY PASSKEY 001234", "OK BLE_SECURITY");
  TEST_ASSERT_TRUE(BLESecurity::bonding);
  TEST_ASSERT_TRUE(BLESecurity::mitm);
  TEST_ASSERT_TRUE(BLESecurity::sc);
  TEST_ASSERT_EQUAL_UINT(1234, BLESecurity::passkey);
  TEST_ASSERT_EQUAL_UINT(ESP_IO_CAP_OUT, BLESecurity::capability);
  expect_reply("BLE_SECURITY JUST_WORKS", "ERROR BLE_CONFIG_LOCKED");
  expect_reply("BLE_SERVICE_ADD A001", "OK BLE_SERVICE_ADD");
  expect_reply("BLE_CHAR_ADD A001 B001 READ,WRITE", "OK BLE_CHAR_ADD");
  expect_reply("BLE_CHAR_ADD A001 B002 NOTIFY", "ERROR SECURE_NOTIFY_UNSUPPORTED");
  auto &ch = first_characteristic();
#if defined(CONFIG_BLUEDROID_ENABLED)
  TEST_ASSERT_EQUAL_UINT(ESP_GATT_PERM_READ_ENC_MITM | ESP_GATT_PERM_WRITE_ENC_MITM, ch.permissions);
#else
  TEST_ASSERT_BITS_HIGH(BLECharacteristic::PROPERTY_READ_AUTHEN | BLECharacteristic::PROPERTY_WRITE_AUTHEN, ch.properties);
#endif
}
int main() { UNITY_BEGIN(); RUN_TEST(test_passkey_security); return UNITY_END(); }
