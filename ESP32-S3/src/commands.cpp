#include "commands.h"
#include "HardwareSerial.h"
#include "led.h"

const char *commands_handle(const String &command) {
  if (command == "PING") {
    return "PONG";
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
