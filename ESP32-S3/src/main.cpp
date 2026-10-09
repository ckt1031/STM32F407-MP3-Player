#include <Arduino.h>

void setup() {
  Serial.begin(115200);
  Serial.println("ESP32-S3 initialized!");
}

void loop() {
  Serial.println("Hello from ESP32-S3!");
  delay(1000);
}
