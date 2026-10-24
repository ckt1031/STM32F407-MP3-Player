#ifndef LED_H
#define LED_H

#include <Arduino.h>

// Original ESP32-S3-DevKitC-1 onboard addressable RGB LED.
// It receives color data on GPIO48; it is not controlled with LEDC PWM.
namespace ConfigLED {
// We tested only GPIO48 works on my S3-DevKitC-1 board.
// GPIO38 DOES NOT work, even though the datasheet says it should.
constexpr int Pin = 48;              // GPIO pin for the onboard RGB LED
constexpr uint8_t OffBrightness = 0; // LED off
constexpr uint8_t OnBrightness =
    128; // Approximately 50% of the 0-255 color range
} // namespace ConfigLED

// Send an all-zero color frame to turn the LED off at startup.
void setupLED();
// Set equal red/green/blue levels: 0 is off, 255 is full white.
// Arduino's rgbLedWrite() does not return a success/failure status.
void setLEDBrightness(uint8_t brightness);
// Send the off color; no PWM or GPIO detach is needed.
void shutdownLED();

#endif
