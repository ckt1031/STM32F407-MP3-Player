#pragma once

#include "Arduino.h"
#include <cctype>
#include <memory>

// These doubles record calls and inject failures. They do not implement BLE.
constexpr uint16_t ESP_GATT_PERM_READ = 1;
constexpr uint16_t ESP_GATT_PERM_WRITE = 16;
constexpr uint16_t ESP_GATT_PERM_READ_ENCRYPTED = 2;
constexpr uint16_t ESP_GATT_PERM_READ_ENC_MITM = 4;
constexpr uint16_t ESP_GATT_PERM_WRITE_ENCRYPTED = 32;
constexpr uint16_t ESP_GATT_PERM_WRITE_ENC_MITM = 64;
constexpr uint8_t ESP_IO_CAP_OUT = 0;
constexpr uint8_t ESP_IO_CAP_NONE = 3;
class BLESecurity {
public:
  static inline uint8_t capability = 0;
  static inline bool bonding = false, mitm = false, sc = false;
  static inline uint32_t passkey = 0;
  void setCapability(uint8_t value) { capability = value; }
  void setAuthenticationMode(bool b, bool m, bool s) { bonding = b; mitm = m; sc = s; }
  void setPassKey(bool, uint32_t value) { passkey = value; }
};

class BLEUUID {
  String uuid;

public:
  explicit BLEUUID(String value) : uuid(value) {
    std::transform(uuid.begin(), uuid.end(), uuid.begin(),
                   [](unsigned char c) { return std::tolower(c); });
    // Model Bluetooth base-UUID equivalence for lookup/duplicate tests.
    if (uuid.length() == 4) {
      uuid = "0000" + uuid;
    }
    if (uuid.length() == 8) {
      uuid += "-0000-1000-8000-00805f9b34fb";
    }
  }
  bool equals(const BLEUUID &other) const { return uuid == other.uuid; }
  String toString() const { return uuid; }
};

class BLEServer;
class BLECharacteristic;
class BLEServerCallbacks {
public:
  virtual ~BLEServerCallbacks() = default;
  virtual void onConnect(BLEServer *) {}
  virtual void onDisconnect(BLEServer *) {}
};
class BLECharacteristicCallbacks {
public:
  virtual ~BLECharacteristicCallbacks() = default;
  virtual void onWrite(BLECharacteristic *) {}
};
class BLE2902 {};
class BLE2901 {
public:
  String description;
  uint16_t permissions = 0;
  void setDescription(const String &value) { description = value; }
  void setAccessPermissions(uint16_t value) { permissions = value; }
};

class BLECharacteristic {
  BLEUUID uuid;

public:
#if defined(CONFIG_BLUEDROID_ENABLED)
  static constexpr uint32_t PROPERTY_READ = 1;
  static constexpr uint32_t PROPERTY_WRITE = 2;
  static constexpr uint32_t PROPERTY_NOTIFY = 4;
#else
  static constexpr uint32_t PROPERTY_READ = 2;
  static constexpr uint32_t PROPERTY_WRITE = 8;
  static constexpr uint32_t PROPERTY_NOTIFY = 16;
  static constexpr uint32_t PROPERTY_READ_ENC = 32;
  static constexpr uint32_t PROPERTY_READ_AUTHEN = 64;
  static constexpr uint32_t PROPERTY_WRITE_ENC = 128;
  static constexpr uint32_t PROPERTY_WRITE_AUTHEN = 256;
#endif
  uint32_t properties;
  uint16_t permissions = 0;
  bool permissionsSet = false;
  String value;
  unsigned int notifications = 0;
  BLECharacteristicCallbacks *callbacks = nullptr;
  std::vector<std::unique_ptr<BLE2902>> descriptors;
  std::vector<std::unique_ptr<BLE2901>> descriptions;

  BLECharacteristic(BLEUUID id, uint32_t flags) : uuid(id), properties(flags) {}
  BLEUUID getUUID() const { return uuid; }
  String getValue() const { return value; }
  size_t getLength() const { return value.length(); }
  uint32_t getProperties() const { return properties; }
  void setValue(const uint8_t *data, size_t size) {
    value = std::string(reinterpret_cast<const char *>(data), size);
  }
  void notify() { ++notifications; }
  void setAccessPermissions(uint16_t flags) {
    permissions = flags;
    permissionsSet = true;
  }
  void setCallbacks(BLECharacteristicCallbacks *handler) {
    callbacks = handler;
  }
  void addDescriptor(BLE2901 *descriptor) { descriptions.emplace_back(descriptor); }
  void addDescriptor(BLE2902 *descriptor) {
    descriptors.emplace_back(descriptor);
  }
};

class BLEService {
  BLEUUID uuid;

public:
  uint32_t handles;
  unsigned int starts = 0;
  bool allowStart = true;
  bool allowCharacteristic = true;
  std::vector<std::unique_ptr<BLECharacteristic>> characteristics;

  BLEService(BLEUUID id, uint32_t count) : uuid(id), handles(count) {}
  BLEUUID getUUID() const { return uuid; }
  BLECharacteristic *getCharacteristic(BLEUUID id) {
    for (auto &characteristic : characteristics) {
      if (characteristic->getUUID().equals(id)) {
        return characteristic.get();
      }
    }
    return nullptr;
  }
  BLECharacteristic *createCharacteristic(BLEUUID id, uint32_t flags) {
    if (!allowCharacteristic) {
      return nullptr;
    }
    characteristics.emplace_back(new BLECharacteristic(id, flags));
    return characteristics.back().get();
  }
  bool start() {
    ++starts;
    return allowStart;
  }
};

class BLEServer {
public:
  BLEServerCallbacks *callbacks = nullptr;
  bool started = false;
  bool allowStart = true;
  bool allowService = true;
  unsigned int starts = 0;
  uint32_t connectedCount = 0;
  std::vector<std::unique_ptr<BLEService>> services;

  uint32_t getConnectedCount() const { return connectedCount; }
  void setCallbacks(BLEServerCallbacks *handler) { callbacks = handler; }
  void start() {
    ++starts;
    started = allowStart;
  }
  bool isStarted() const { return started; }
  BLEService *createService(BLEUUID id, uint32_t handles) {
    if (!allowService) {
      return nullptr;
    }
    services.emplace_back(new BLEService(id, handles));
    return services.back().get();
  }
};

class BLEAdvertising {
public:
  unsigned int starts = 0;
  unsigned int stops = 0;
  bool allowStart = true;
  bool allowStop = true;
  bool scanResponse = false;
  std::vector<BLEUUID> advertisedUUIDs;

  void addServiceUUID(BLEUUID uuid) { advertisedUUIDs.push_back(uuid); }
  void setScanResponse(bool enabled) { scanResponse = enabled; }
  bool start() {
    ++starts;
    return allowStart;
  }
  bool stop() {
    ++stops;
    return allowStop;
  }
};

class BLEDevice {
public:
  static bool initialized;
  static bool allowInit;
  static bool allowServer;
  static String name;
  static BLEServer server;
  static BLEAdvertising advertising;

  static bool getInitialized() { return initialized; }
  static bool init(const String &value) {
    if (!allowInit) {
      return false;
    }
    name = value;
    initialized = true;
    return true;
  }
  static BLEServer *createServer() { return allowServer ? &server : nullptr; }
  static BLEAdvertising *getAdvertising() { return &advertising; }
};
