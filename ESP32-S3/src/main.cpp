#include "commands.h"
#include "led.h"
#include <Arduino.h>

static constexpr int RX_PIN = 44; // RX pin for serial communication
static constexpr int TX_PIN = 43; // TX pin for serial communication

void setup() {
  // Send the RGB LED an off color before initializing either serial connection.
  setupLED();

  // Initialize USB-Serial communication
  Serial.begin(115200);

  // Initialize TX/RX pins for serial communication
  Serial1.begin(115200, SERIAL_8N1, RX_PIN, TX_PIN);

  // Print a message to indicate that the ESP32-S3 is ready
  Serial.println("ESP32-S3 is ready!");
  Serial1.print("ESP_READY\r\n");
}

void loop() {
  // Listen for incoming data on TX/RX pins
  if (Serial1.available() > 0) {
    // Read the line up to the '\n' character
    String command = Serial1.readStringUntil('\n');
    command.trim();            // Also removes '\r' when the sender uses CRLF
    command.replace("\0", ""); // Remove any null characters that may be present

    if (command == "REBOOT") {
      // Finish the acknowledgement before restarting the UART and BLE stack.
      Serial1.print("OK REBOOT\r\n");
      Serial1.flush();
      ESP.restart();
    } else if (command.length() > 0) {
      const char *reply = commands_handle(command);
      // One UART write keeps the reply intact alongside BLE events.
      Serial1.print(String(reply) + "\r\n");
    }
  }
}
