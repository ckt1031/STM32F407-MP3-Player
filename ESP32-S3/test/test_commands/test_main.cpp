#include "led.h"
#include "test_support.h"

void setUp() { clear_observations(); }
void tearDown() {}

static void test_ping_and_unknown_commands() {
  expect_reply("PING", "PONG");
  for (const char *command :
       {"", "ping", "PING extra", "BLE_START extra", "BLE_STOP extra",
        "BLE_INITX name", "LED_ON extra"}) {
    expect_reply(command, "ERROR UNKNOWN_COMMAND");
  }
  TEST_ASSERT_FALSE(BLEDevice::getInitialized());
  TEST_ASSERT_TRUE(ledWrites.empty());
  TEST_ASSERT_TRUE(Serial1.writes.empty());
}

static void test_missing_and_malformed_arguments() {
  for (const char *command :
       {"BLE_CHAR_ADD", "BLE_CHAR_ADD A001", "BLE_CHAR_ADD A001 B001",
        "BLE_CHAR_ADD A001  B001 READ"}) {
    expect_reply(command, "ERROR BLE_CHAR_ADD");
  }
  for (const char *command :
       {"BLE_CHAR_SET", "BLE_CHAR_SET A001", "BLE_CHAR_SET A001 B001",
        "BLE_CHAR_SET A001  B001 00"}) {
    expect_reply(command, "ERROR BLE_CHAR_SET");
  }
  for (const char *command : {"BLE_CHAR_NOTIFY", "BLE_CHAR_NOTIFY A001"}) {
    expect_reply(command, "ERROR BLE_CHAR_NOTIFY");
  }
  expect_reply("BLE_INIT", "ERROR BLE_INIT");
  expect_reply("BLE_INIT   ", "ERROR BLE_INIT");
  String nulCommand("PING");
  nulCommand += '\0';
  nulCommand += "extra";
  TEST_ASSERT_EQUAL_STRING("ERROR INVALID_COMMAND", commands_handle(nulCommand));
  TEST_ASSERT_FALSE(BLEDevice::getInitialized());
}

static void test_ble_operations_require_initialization() {
  expect_reply("BLE_SERVICE_ADD A001", "ERROR BLE_NOT_INITIALIZED");
  expect_reply("BLE_CHAR_ADD A001 B001 READ", "ERROR BLE_NOT_INITIALIZED");
  expect_reply("BLE_CHAR_SET A001 B001 00", "ERROR BLE_NOT_INITIALIZED");
  expect_reply("BLE_CHAR_NOTIFY A001 B001", "ERROR BLE_NOT_INITIALIZED");
  expect_reply("BLE_START", "ERROR BLE_START");
  expect_reply("BLE_STOP", "ERROR BLE_STOP");
  TEST_ASSERT_EQUAL_UINT(0, BLEDevice::advertising.starts);
  TEST_ASSERT_EQUAL_UINT(0, BLEDevice::advertising.stops);
}

static void test_led_commands_and_startup_send_rgb_frames() {
  setupLED();
  expect_reply("LED_ON", "OK LED_ON");
  expect_reply("LED_OFF", "OK LED_OFF");
  shutdownLED();
  TEST_ASSERT_EQUAL_UINT(4, ledWrites.size());
  const uint8_t expected[] = {0, 128, 0, 0};
  for (size_t i = 0; i < ledWrites.size(); ++i) {
    TEST_ASSERT_EQUAL_INT(48, ledWrites[i].pin);
    TEST_ASSERT_EQUAL_UINT8(expected[i], ledWrites[i].red);
    TEST_ASSERT_EQUAL_UINT8(expected[i], ledWrites[i].green);
    TEST_ASSERT_EQUAL_UINT8(expected[i], ledWrites[i].blue);
  }
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_ping_and_unknown_commands);
  RUN_TEST(test_missing_and_malformed_arguments);
  RUN_TEST(test_ble_operations_require_initialization);
  RUN_TEST(test_led_commands_and_startup_send_rgb_frames);
  return UNITY_END();
}
