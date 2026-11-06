#include "commands.h"
#include "led.h"
#include <Arduino.h>

static constexpr unsigned long SERIAL_BAUD = 115200;
static constexpr int RX_PIN = 44;
static constexpr int TX_PIN = 43;

void setup() {
  // Send the RGB LED an off color before initializing either serial connection.
  setupLED();

  Serial.begin(SERIAL_BAUD);
  Serial1.begin(SERIAL_BAUD, SERIAL_8N1, RX_PIN, TX_PIN);

  Serial.println("ESP32-S3 is ready!");
  Serial1.print("ESP_READY\r\n");
}

void loop() {
  // Listen for incoming data on TX/RX pins
  if (Serial1.available() > 0) {
    // Read the line up to the '\n' character
    String command = Serial1.readStringUntil('\n');
    command.trim(); // Also removes '\r' when the sender uses CRLF

    if (command.length() == sizeof("REBOOT") - 1 && command == "REBOOT") {
      // Finish the acknowledgement before restarting the UART and BLE stack.
      Serial1.print("OK REBOOT\r\n");
      Serial1.flush();

      // Wait 1s to allow the STM32 to finish its UART transmission before
      // restarting.
      delay(1000);

      ESP.restart();
    } else if (command.length() > 0) {
      const char *const reply = commands_handle(command);
      // One UART write keeps the reply intact alongside BLE events.
      Serial1.print(String(reply) + "\r\n");
    }
  }
}
