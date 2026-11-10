#include "commands.h"
#include "led.h"
#include <Arduino.h>

/*
 * ESP32-S3 bridge between the STM32 UART link and the BLE GATT server.
 *
 * Serial1 is the STM32 protocol link. The main loop handles one command per
 * complete line and returns one reply. BLE callbacks may also emit event lines
 * between replies; every outgoing message is framed as one CRLF-terminated
 * line so the STM32 can resynchronize at newline boundaries.
 */

static constexpr unsigned long SERIAL_BAUD = 115200;
static constexpr int RX_PIN = 44;
static constexpr int TX_PIN = 43;

void setup() {
  // Send the RGB LED an off color before initializing either serial connection.
  setupLED();

  Serial.begin(SERIAL_BAUD);
  // USB diagnostics must never delay UART replies if the host stops reading.
  Serial.setTxTimeoutMs(0);
  Serial1.begin(SERIAL_BAUD, SERIAL_8N1, RX_PIN, TX_PIN);

  Serial.println("ESP32-S3 is ready!");
  Serial1.print("ESP_READY\r\n");
}

void loop() {
  // Commands are handled synchronously; BLE events may still be emitted by
  // callbacks while commands_handle() is running.
  if (Serial1.available() > 0) {
    // Read one complete command line. trim() also removes a CR from CRLF.
    String command = Serial1.readStringUntil('\n');
    command.trim();

    if (command.length() == sizeof("REBOOT") - 1 && command == "REBOOT") {
      // Flush the acknowledgement before the reset discards UART state.
      Serial1.print("OK REBOOT\r\n");
      Serial1.flush();

      // Wait 1s to allow the STM32 to finish its UART transmission before
      // restarting.
      delay(1000);

      ESP.restart();
    } else if (command.length() > 0) {
      const char *const reply = commands_handle(command);
      // Keep the reply in one write so a BLE callback cannot split its bytes.
      Serial1.print(String(reply) + "\r\n");
    }
  }
}
