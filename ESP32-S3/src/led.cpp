#include "led.h"

void setupLED() { setLEDBrightness(ConfigLED::OffBrightness); }

void setLEDBrightness(uint8_t brightness) {
  // White uses equal red, green, and blue values. Zero sends an off frame.
  rgbLedWrite(ConfigLED::Pin, brightness, brightness, brightness);
}

void shutdownLED() { setLEDBrightness(ConfigLED::OffBrightness); }
