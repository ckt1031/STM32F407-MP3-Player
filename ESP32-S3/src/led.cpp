#include "led.h"

// Initialize the LEDC peripheral on our pin
void setupLED() { ledcAttach(LED_PIN, LED_FREQ, LED_RESOLUTION); }

// Change the brightness (0 to 255)
void setLEDBrightness(uint8_t brightness) { ledcWrite(LED_PIN, brightness); }

// Shut down LEDC completely and turn off the light
void shutdownLED() {
  ledcWrite(LED_PIN, 0); // Drop voltage to zero
  ledcDetach(LED_PIN);   // Disconnect hardware PWM timer
}
