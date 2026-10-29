#include "commands.h"
#include "HardwareSerial.h"
#include "ble.h"
#include "led.h"

const char *commands_handle(const String &command) {
  // A NUL byte can truncate text in Arduino and BLE string operations.
  for (size_t i = 0; i < command.length(); ++i) {
    if (command[i] == '\0') {
      return "ERROR INVALID_COMMAND";
    }
  }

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

  if (command == "BLE_SECURITY" || command.startsWith("BLE_SECURITY ")) {
    String mode = command.substring(12);
    mode.trim();
    return ble_security(mode);
  }

  if (command == "BLE_SERVICE_ADD" || command.startsWith("BLE_SERVICE_ADD ")) {
    String arguments = command.substring(15);
    arguments.trim();
    const int space = arguments.indexOf(' ');
    const String uuid = space < 0 ? arguments : arguments.substring(0, space);
    String label = space < 0 ? "" : arguments.substring(space + 1);
    label.trim();
    return ble_service_add(uuid, label);
  }

  if (command == "BLE_CHAR_ADD" || command.startsWith("BLE_CHAR_ADD ")) {
    String arguments = command.substring(12); // Text after "BLE_CHAR_ADD"
    arguments.trim();
    const int firstSpace = arguments.indexOf(' ');
    const int secondSpace = arguments.indexOf(' ', firstSpace + 1);
    if (firstSpace <= 0 || secondSpace <= firstSpace + 1) {
      return "ERROR BLE_CHAR_ADD";
    }
    const String serviceUuid = arguments.substring(0, firstSpace);
    const String characteristicUuid =
        arguments.substring(firstSpace + 1, secondSpace);
    const String remainder = arguments.substring(secondSpace + 1);
    const int thirdSpace = remainder.indexOf(' ');
    const String properties =
        thirdSpace < 0 ? remainder : remainder.substring(0, thirdSpace);
    String description =
        thirdSpace < 0 ? "" : remainder.substring(thirdSpace + 1);
    description.trim();
    return ble_char_add(serviceUuid, characteristicUuid, properties,
                        description);
  }

  if (command == "BLE_CHAR_SET" || command.startsWith("BLE_CHAR_SET ")) {
    String arguments = command.substring(12); // Text after "BLE_CHAR_SET"
    arguments.trim();
    const int firstSpace = arguments.indexOf(' ');
    const int secondSpace = arguments.indexOf(' ', firstSpace + 1);
    if (firstSpace <= 0 || secondSpace <= firstSpace + 1) {
      return "ERROR BLE_CHAR_SET";
    }
    const String serviceUuid = arguments.substring(0, firstSpace);
    const String characteristicUuid =
        arguments.substring(firstSpace + 1, secondSpace);
    const String hexValue = arguments.substring(secondSpace + 1);
    return ble_char_set(serviceUuid, characteristicUuid, hexValue);
  }

  if (command == "BLE_CHAR_NOTIFY" || command.startsWith("BLE_CHAR_NOTIFY ")) {
    String arguments = command.substring(15); // Text after "BLE_CHAR_NOTIFY"
    arguments.trim();
    const int space = arguments.indexOf(' ');
    if (space <= 0 || space == static_cast<int>(arguments.length()) - 1) {
      return "ERROR BLE_CHAR_NOTIFY";
    }
    const String serviceUuid = arguments.substring(0, space);
    const String characteristicUuid = arguments.substring(space + 1);
    return ble_char_notify(serviceUuid, characteristicUuid);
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
