#include "BLEDevice.h"

bool String::failReserve = false;
bool BLEDevice::initialized = false;
bool BLEDevice::allowInit = true;
bool BLEDevice::allowServer = true;
String BLEDevice::name;
BLEServer BLEDevice::server;
BLEAdvertising BLEDevice::advertising;

SerialFake Serial;
SerialFake Serial1;
unsigned long fakeMillis = 0;

unsigned long millis() { return fakeMillis; }
std::vector<LedWrite> ledWrites;

void rgbLedWrite(int pin, uint8_t red, uint8_t green, uint8_t blue) {
  ledWrites.push_back({pin, red, green, blue});
}
