#include "led.h"

void setupLED() {
  setLEDBrightness(LED_OFF_BRIGHTNESS);
}

void setLEDBrightness(uint8_t brightness) {
  // White uses equal red, green, and blue values. Zero sends an off frame.
  rgbLedWrite(LED_PIN, brightness, brightness, brightness);
}

void shutdownLED() {
  setLEDBrightness(LED_OFF_BRIGHTNESS);
}
