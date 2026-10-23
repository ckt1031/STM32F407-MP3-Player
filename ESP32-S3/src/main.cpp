#include "led.h"
#include <Arduino.h>

#define RX_PIN 44
#define TX_PIN 43

void setup() {
  // Initialize the LED strip
  setupLED();
  ledcWrite(LED_PIN, 0); // Start with the LED strip turned off

  // Initialize USB-Serial communication
  Serial.begin(115200);

  // Initialize TX/RX pins for serial communication
  Serial1.begin(115200, SERIAL_8N1, RX_PIN, TX_PIN);

  // Print a message to indicate that the ESP32-S3 is ready
  Serial.println("ESP32-S3 is ready!");
}

void loop() {
  // Listen for incoming data on TX/RX pins
  if (Serial1.available() > 0) {
    // Read the line up to the '\n' character
    String incoming = Serial1.readStringUntil('\n');

    if (incoming.length() > 0) {
      if (incoming == "LED_ON") {
        // Turn on the LED strip
        setLEDBrightness(128);
        Serial.println("LED ON");

        // Send back a confirmation message to STM32
        Serial1.println("OK LED_ON");
      } else if (incoming == "LED_OFF") {
        // Turn off the LED strip
        shutdownLED();
        Serial.println("LED OFF");

        // Send back a confirmation message to STM32
        Serial1.println("OK LED_OFF");
      } else {
        Serial.println("Unknown command: " + incoming);
      }
    }
  }
}
