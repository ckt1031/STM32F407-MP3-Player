#include "commands.h"
#include "HardwareSerial.h"
#include "ble.h"
#include "led.h"

const char *commands_handle(const String &command) {
  if (command == "PING") {
    return "PONG";
  }

  if (command == "BLE_INIT" || command.startsWith("BLE_INIT ")) {
    String deviceName = command.substring(8); // Text after "BLE_INIT"
    deviceName.trim(); // Remove leading/trailing whitespace
    if (!ble_init(deviceName)) {
      return "ERROR BLE_INIT";
    }
    return "OK BLE_INIT";
  }

  if (command == "BLE_START") {
    if (!ble_start()) {
      return "ERROR BLE_START";
    }
    return "OK BLE_START";
  }

  if (command == "BLE_STOP") {
    if (!ble_stop()) {
      return "ERROR BLE_STOP";
    }
    return "OK BLE_STOP";
  }

  if (command == "LED_ON") {
    setLEDBrightness(ConfigLED::OnBrightness);
    return "OK LED_ON";
  }

  if (command == "LED_OFF") {
    setLEDBrightness(ConfigLED::OffBrightness);
    return "OK LED_OFF";
  }

  Serial.println("Received unknown command: " + command);

  return "ERROR UNKNOWN_COMMAND";
}
