#include "commands.h"
#include "HardwareSerial.h"
#include "ble.h"
#include "led.h"
#include <esp_random.h>
#include <stdio.h>
#include <string.h>

static bool command_arguments(const String &command, const char *name,
                              String &arguments) {
  const size_t nameLength = strlen(name);
  if (command == name) {
    arguments = "";
  } else if (command.length() > nameLength && command.startsWith(name) &&
             command[nameLength] == ' ') {
    arguments = command.substring(nameLength);
  } else {
    return false;
  }
  arguments.trim();
  return true;
}

static bool parse_service_characteristic(const String &arguments,
                                         String &serviceUuid,
                                         String &characteristicUuid,
                                         String &remainder) {
  const int firstSpace = arguments.indexOf(' ');
  const int secondSpace = arguments.indexOf(' ', firstSpace + 1);
  if (firstSpace <= 0 || secondSpace <= firstSpace + 1) {
    return false;
  }
  serviceUuid = arguments.substring(0, firstSpace);
  characteristicUuid = arguments.substring(firstSpace + 1, secondSpace);
  remainder = arguments.substring(secondSpace + 1);
  return true;
}

// Read-only system identity for periodic controller checks. The boot ID is
// generated once per boot; a change after a successful poll means the ESP32
// reset and lost its BLE configuration.
static const char *system_status() {
  static const uint32_t bootId = esp_random();
  static char reply[64];
  snprintf(reply, sizeof(reply), "OK SYSTEM_STATUS %08X %u %s",
           static_cast<unsigned>(bootId),
           static_cast<unsigned>(millis()), ble_state_name());
  return reply;
}

const char *commands_handle(const String &command) {
  // A NUL byte can truncate text in Arduino and BLE string operations.
  for (size_t i = 0; i < command.length(); ++i) {
    if (command[i] == '\0') {
      return "ERROR INVALID_COMMAND";
    }
  }

  // SYNC and polled status stay off the USB diagnostic console.
  // The leading newline ends a possibly damaged STM32 receive line. The
  // following reply is ordered after all previous UART commands.
  if (command == "SYNC") {
    return "\r\nOK SYNC";
  }
  if (command == "SYSTEM_STATUS") {
    return system_status();
  }

  // Print the command to the serial console for debugging.
  Serial.println("[Received]: " + command);

  if (command == "PING") {
    return "PONG";
  }

  String arguments;
  if (command_arguments(command, "BLE_INIT", arguments)) {
    String deviceName = arguments;
    if (!ble_init(deviceName)) {
      return "ERROR BLE_INIT";
    }
    return "OK BLE_INIT";
  }

  if (command_arguments(command, "BLE_SECURITY", arguments)) {
    return ble_security(arguments);
  }

  if (command_arguments(command, "BLE_SERVICE_ADD", arguments)) {
    const int space = arguments.indexOf(' ');
    const String uuid = space < 0 ? arguments : arguments.substring(0, space);
    String label = space < 0 ? "" : arguments.substring(space + 1);
    label.trim();
    return ble_service_add(uuid, label);
  }

  if (command_arguments(command, "BLE_CHAR_ADD", arguments)) {
    String serviceUuid;
    String characteristicUuid;
    String remainder;
    if (!parse_service_characteristic(arguments, serviceUuid,
                                      characteristicUuid, remainder)) {
      return "ERROR BLE_CHAR_ADD";
    }
    const int thirdSpace = remainder.indexOf(' ');
    const String properties =
        thirdSpace < 0 ? remainder : remainder.substring(0, thirdSpace);
    String description =
        thirdSpace < 0 ? "" : remainder.substring(thirdSpace + 1);
    description.trim();
    return ble_char_add(serviceUuid, characteristicUuid, properties,
                        description);
  }

  if (command_arguments(command, "BLE_CHAR_SET", arguments)) {
    String serviceUuid;
    String characteristicUuid;
    String hexValue;
    if (!parse_service_characteristic(arguments, serviceUuid,
                                      characteristicUuid, hexValue)) {
      return "ERROR BLE_CHAR_SET";
    }
    return ble_char_set(serviceUuid, characteristicUuid, hexValue);
  }

  if (command_arguments(command, "BLE_CHAR_NOTIFY", arguments)) {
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
