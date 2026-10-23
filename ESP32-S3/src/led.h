#ifndef LED_H
#define LED_H

#include <Arduino.h>

// Original ESP32-S3-DevKitC-1 onboard addressable RGB LED.
// It receives color data on GPIO48; it is not controlled with LEDC PWM.
#define LED_PIN 48
#define LED_OFF_BRIGHTNESS 0
#define LED_ON_BRIGHTNESS 128 // Approximately 50% of the 0-255 color range

// Send an all-zero color frame to turn the LED off at startup.
void setupLED();
// Set equal red/green/blue levels: 0 is off, 255 is full white.
// Arduino's rgbLedWrite() does not return a success/failure status.
void setLEDBrightness(uint8_t brightness);
// Send the off color; no PWM or GPIO detach is needed.
void shutdownLED();

#endif
