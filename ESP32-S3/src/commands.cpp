#include "commands.h"
#include "HardwareSerial.h"
#include "led.h"

const char *commands_handle(const String &command) {
  if (command == "PING") {
    return "PONG";
  }

  if (command == "LED_ON") {
    setLEDBrightness(LED_ON_BRIGHTNESS);
    return "OK LED_ON";
  }

  if (command == "LED_OFF") {
    setLEDBrightness(LED_OFF_BRIGHTNESS);
    return "OK LED_OFF";
  }

  Serial.println("Received unknown command: " + command);

  return "ERROR UNKNOWN_COMMAND";
}
