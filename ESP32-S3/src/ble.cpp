#include "ble.h"
#include "HardwareSerial.h"
#include <BLEDevice.h>
#include <BLEServer.h>

// Safeguard against overly long device names that could cause issues.
static constexpr size_t MAX_DEVICE_NAME_LENGTH = 20;

// BLE calls these functions when a phone connects or disconnects.
class ServerCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer *) override { Serial.println("BLE_CONNECTED"); }

  void onDisconnect(BLEServer *) override {
    Serial.println("BLE_DISCONNECTED");
  }
};

static ServerCallbacks serverCallbacks;

bool ble_init(const String &deviceName) {
  if (deviceName.length() == 0 ||
      deviceName.length() > MAX_DEVICE_NAME_LENGTH ||
      BLEDevice::getInitialized()) {
    Serial.println("Invalid device name or BLE already initialized.");
    return false;
  }
  if (!BLEDevice::init(deviceName)) {
    Serial.println("Failed to initialize BLE device.");
    return false;
  }

  BLEServer *server = BLEDevice::createServer();
  if (server == nullptr) {
    Serial.println("Failed to create BLE server.");
    return false;
  }
  server->setCallbacks(&serverCallbacks);
  server->start();

  // Let a BLE scanner read the device name in the advertising/scan response.
  BLEDevice::getAdvertising()->setScanResponse(true);
  Serial.println("BLE initialized: " + deviceName);
  return true;
}

bool ble_start() {
  if (!BLEDevice::getInitialized()) {
    Serial.println("BLE not initialized. Call ble_init() first.");
    return false;
  }
  if (!BLEDevice::getAdvertising()->start()) {
    Serial.println("Failed to start BLE advertising.");
    return false;
  }
  Serial.println("BLE advertising start requested.");
  return true;
}

bool ble_stop() {
  if (!BLEDevice::getInitialized()) {
    Serial.println("BLE not initialized. Call ble_init() first.");
    return false;
  }
  if (!BLEDevice::getAdvertising()->stop()) {
    Serial.println("Failed to stop BLE advertising.");
    return false;
  }
  Serial.println("BLE advertising stop requested.");
  return true;
}
