#ifndef LED_H
#define LED_H

#include <Arduino.h>

// Define the GPIO pin used for the LED
//
// LED strip is used for debugging purposes,
// it will be used to indicate the status of the ESP32-S3
#define LED_PIN 48
#define LED_FREQ 5000    // 5 kHz frequency
#define LED_RESOLUTION 8 // 8-bit resolution (values from 0-255)

// Declare the functions so other files can see them
void setupLED();
void setLEDBrightness(uint8_t brightness);
void shutdownLED();

#endif
