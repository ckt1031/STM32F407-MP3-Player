#include "ble.h"
#include "HardwareSerial.h"
#include <BLE2901.h>
#include <BLEDevice.h>
#include <BLESecurity.h>
#include <BLEServer.h>
#include <ctype.h>
#if defined(CONFIG_BLUEDROID_ENABLED)
#include <BLE2902.h>
#endif

/*
 * GATT database builder and BLE event bridge.
 *
 * UART commands create services and characteristics and store values. Phone
 * writes and connection changes are forwarded to the STM32 as unsolicited UART
 * lines. Callbacks do not parse player commands; they only serialize one
 * complete event for the STM32 to validate and apply.
 */

// Safeguard against overly long device names that could cause issues.
static constexpr size_t MAX_DEVICE_NAME_LENGTH = 20;
static constexpr size_t MAX_DEBUG_NAME_LENGTH = 64;
static constexpr size_t MAX_SERVICES = 4;
static constexpr size_t MAX_CHARACTERISTICS_PER_SERVICE = 8;
static constexpr size_t MAX_VALUE_LENGTH = 512;
// Default ATT MTU is 23 bytes, including 3 bytes of notification overhead.
static constexpr size_t MAX_NOTIFICATION_LENGTH = 20;
// One service declaration, plus declaration, value, CCCD and description per
// characteristic.
static constexpr uint32_t SERVICE_HANDLE_COUNT =
    1 + 4 * MAX_CHARACTERISTICS_PER_SERVICE;

// Each service owns a callback so writes include their service UUID.
class CharacteristicCallbacks : public BLECharacteristicCallbacks {
public:
  BLEService *service = nullptr;

  void onWrite(BLECharacteristic *characteristic) override {
    static constexpr char HEX_DIGITS[] = "0123456789ABCDEF";
    const String value = characteristic->getValue();
    const String serviceUuid = service->getUUID().toString();
    const String characteristicUuid = characteristic->getUUID().toString();
    String line;
    constexpr size_t prefixLength = sizeof("BLE_WRITE   \r\n") - 1;
    if (serviceUuid.length() == 0 || characteristicUuid.length() == 0 ||
        !line.reserve(prefixLength + serviceUuid.length() +
                      characteristicUuid.length() + value.length() * 2) ||
        !line.concat("BLE_WRITE ") || !line.concat(serviceUuid) ||
        !line.concat(" ") || !line.concat(characteristicUuid) ||
        !line.concat(" ")) {
      Serial1.print("BLE_WRITE_FAILED\r\n");
      Serial.println("BLE_WRITE forwarding failed: out of memory.");
      return;
    }
    // Hex keeps binary bytes and newlines inside one UART event.
    for (size_t i = 0; i < value.length(); ++i) {
      const uint8_t byte = static_cast<uint8_t>(value[i]);
      line += HEX_DIGITS[byte >> 4];   // First hex digit: upper 4 bits.
      line += HEX_DIGITS[byte & 0x0F]; // Second hex digit: lower 4 bits.
    }
    line += "\r\n";
    // One write per complete line. The Arduino serial driver serializes writes,
    // so a callback and the main loop cannot interleave bytes within this line.
    Serial1.print(line);
    Serial.print(line);
  }
};

struct ServiceEntry {
  BLEService *service;
  size_t characteristicCount;
  CharacteristicCallbacks callbacks;
};

// UART owns configuration; callbacks only forward phone writes.
static BLEServer *server = nullptr;
static ServiceEntry services[MAX_SERVICES] = {};
static size_t serviceCount = 0;
static bool configurationLocked = false;
static bool securityConfigured = false;
static bool securityEnabled = false;
static bool passkeySecurity = false;
// Whether advertising should be active. The stack stops advertising when a
// phone connects and does not resume it after disconnect, so the disconnect
// callback clears this to keep SYSTEM_STATUS truthful.
static bool advertising = false;

// Convert one hex digit to 0-15, or return -1 for invalid input.
static int hex_digit(char digit) {
  if (digit >= '0' && digit <= '9') {
    return digit - '0';
  }
  const int lower = tolower(static_cast<unsigned char>(digit));
  if (lower >= 'a' && lower <= 'f') {
    return lower - 'a' + 10;
  }
  return -1;
}

static bool valid_uuid(const String &uuid) {
  const size_t length = uuid.length();
  if (length != 4 && length != 8 && length != 36) {
    return false;
  }
  for (size_t i = 0; i < length; ++i) {
    if (length == 36 && (i == 8 || i == 13 || i == 18 || i == 23)) {
      if (uuid[i] != '-') {
        return false;
      }
    } else if (hex_digit(uuid[i]) < 0) {
      return false;
    }
  }
  return true;
}

static ServiceEntry *find_service(const String &uuid) {
  BLEUUID target(uuid);
  for (size_t i = 0; i < serviceCount; ++i) {
    if (services[i].service->getUUID().equals(target)) {
      return &services[i];
    }
  }
  return nullptr;
}

static BLECharacteristic *find_characteristic(const String &serviceUuid,
                                              const String &characteristicUuid,
                                              const char *&error) {
  if (server == nullptr) {
    error = "ERROR BLE_NOT_INITIALIZED";
    return nullptr;
  }
  if (!valid_uuid(serviceUuid) || !valid_uuid(characteristicUuid)) {
    error = "ERROR INVALID_UUID";
    return nullptr;
  }
  ServiceEntry *entry = find_service(serviceUuid);
  if (entry == nullptr) {
    error = "ERROR SERVICE_NOT_FOUND";
    return nullptr;
  }
  BLECharacteristic *characteristic =
      entry->service->getCharacteristic(BLEUUID(characteristicUuid));
  if (characteristic == nullptr) {
    error = "ERROR CHARACTERISTIC_NOT_FOUND";
    return nullptr;
  }
  error = nullptr;
  return characteristic;
}

static bool parse_properties(const String &text, uint32_t &properties) {
  properties = 0;
  unsigned int start = 0;
  while (true) {
    const int comma = text.indexOf(',', start);
    const String property =
        comma < 0 ? text.substring(start) : text.substring(start, comma);
    uint32_t flag;
    if (property == "READ") {
      flag = BLECharacteristic::PROPERTY_READ;
    } else if (property == "WRITE") {
      flag = BLECharacteristic::PROPERTY_WRITE;
    } else if (property == "NOTIFY") {
      flag = BLECharacteristic::PROPERTY_NOTIFY;
    } else {
      return false;
    }
    if ((properties & flag) != 0) {
      return false; // Reject repeated flags, too.
    }
    properties |= flag;
    if (comma < 0) {
      return true;
    }
    start = static_cast<unsigned int>(comma) + 1;
  }
}

// BLE calls these functions when a phone connects or disconnects.
class ServerCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer *) override {
    Serial1.print("BLE_CONNECTED\r\n");
    Serial.println("BLE_CONNECTED");
  }

  void onDisconnect(BLEServer *) override {
    // The stack does not resume advertising by itself after a disconnect.
    advertising = false;
    Serial1.print("BLE_DISCONNECTED\r\n");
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

  server = BLEDevice::createServer();
  if (server == nullptr) {
    Serial.println("Failed to create BLE server.");
    return false;
  }
  server->setCallbacks(&serverCallbacks);

  // Let a BLE scanner read the device name in the advertising/scan response.
  BLEDevice::getAdvertising()->setScanResponse(true);
  Serial.println("BLE initialized: " + deviceName);
  return true;
}

const char *ble_security(const String &mode) {
  if (server == nullptr) {
    return "ERROR BLE_NOT_INITIALIZED";
  }
  if (configurationLocked || serviceCount != 0 || securityConfigured) {
    return "ERROR BLE_CONFIG_LOCKED";
  }
  bool passkey = mode.startsWith("PASSKEY ");
  uint32_t code = 0;
  if (passkey) {
    String digits = mode.substring(8);
    if (digits.length() != 6) {
      return "ERROR BLE_SECURITY";
    }
    for (size_t i = 0; i < digits.length(); ++i) {
      if (digits[i] < '0' || digits[i] > '9') {
        return "ERROR BLE_SECURITY";
      }
      code = code * 10 + static_cast<uint32_t>(digits[i] - '0');
    }
  } else if (mode != "JUST_WORKS") {
    return "ERROR BLE_SECURITY";
  }
  // The controller supplies the code out of band; the phone enters it.
  static BLESecurity security;
  security.setCapability(passkey ? ESP_IO_CAP_OUT : ESP_IO_CAP_NONE);
  security.setAuthenticationMode(true, passkey, true);
  if (passkey) {
    security.setPassKey(true, code);
  }
  securityEnabled = true;
  passkeySecurity = passkey;
  securityConfigured = true;
  return "OK BLE_SECURITY";
}

const char *ble_service_add(const String &serviceUuid, const String &label) {
  if (server == nullptr) {
    return "ERROR BLE_NOT_INITIALIZED";
  }
  if (configurationLocked) {
    return "ERROR BLE_CONFIG_LOCKED";
  }
  if (!valid_uuid(serviceUuid)) {
    return "ERROR INVALID_UUID";
  }
  if (label.length() > MAX_DEBUG_NAME_LENGTH) {
    return "ERROR NAME_TOO_LONG";
  }
  if (find_service(serviceUuid) != nullptr) {
    return "ERROR DUPLICATE_UUID";
  }
  if (serviceCount == MAX_SERVICES) {
    return "ERROR SERVICE_LIMIT";
  }

  BLEService *service =
      server->createService(BLEUUID(serviceUuid), SERVICE_HANDLE_COUNT);
  if (service == nullptr) {
    return "ERROR BLE_SERVICE_ADD";
  }
  ServiceEntry &entry = services[serviceCount++];
  entry.service = service;
  entry.characteristicCount = 0;
  entry.callbacks.service = service;
  // Advertise the UART-supplied UUID for Web Bluetooth service filters.
  BLEDevice::getAdvertising()->addServiceUUID(BLEUUID(serviceUuid));
  if (label.length() > 0) {
    Serial.println("BLE service " + serviceUuid + ": " + label);
  }
  return "OK BLE_SERVICE_ADD";
}

const char *ble_char_add(const String &serviceUuid,
                         const String &characteristicUuid,
                         const String &propertyText,
                         const String &description) {
  if (server == nullptr) {
    return "ERROR BLE_NOT_INITIALIZED";
  }
  if (configurationLocked) {
    return "ERROR BLE_CONFIG_LOCKED";
  }
  if (!valid_uuid(serviceUuid) || !valid_uuid(characteristicUuid)) {
    return "ERROR INVALID_UUID";
  }
  if (description.length() > MAX_DEBUG_NAME_LENGTH) {
    return "ERROR NAME_TOO_LONG";
  }
  uint32_t properties;
  if (!parse_properties(propertyText, properties)) {
    return "ERROR INVALID_PROPERTIES";
  }

  // The library cannot enforce authenticated notification delivery in passkey
  // mode; Bluedroid also lacks per-peer encryption checks for notifications.
  if (securityEnabled &&
      (properties & BLECharacteristic::PROPERTY_NOTIFY) != 0 &&
#if defined(CONFIG_BLUEDROID_ENABLED)
      true
#else
      passkeySecurity
#endif
  ) {
    return "ERROR SECURE_NOTIFY_UNSUPPORTED";
  }
#if !defined(CONFIG_BLUEDROID_ENABLED)
  if (securityEnabled) {
    if ((properties & (BLECharacteristic::PROPERTY_READ |
                       BLECharacteristic::PROPERTY_NOTIFY)) != 0) {
      properties |= passkeySecurity ? BLECharacteristic::PROPERTY_READ_AUTHEN
                                    : BLECharacteristic::PROPERTY_READ_ENC;
    }
    if ((properties & BLECharacteristic::PROPERTY_WRITE) != 0) {
      properties |= passkeySecurity ? BLECharacteristic::PROPERTY_WRITE_AUTHEN
                                    : BLECharacteristic::PROPERTY_WRITE_ENC;
    }
  }
#endif

  ServiceEntry *entry = find_service(serviceUuid);
  if (entry == nullptr) {
    return "ERROR SERVICE_NOT_FOUND";
  }
  if (entry->service->getCharacteristic(BLEUUID(characteristicUuid)) !=
      nullptr) {
    return "ERROR DUPLICATE_UUID";
  }
  if (entry->characteristicCount == MAX_CHARACTERISTICS_PER_SERVICE) {
    return "ERROR CHARACTERISTIC_LIMIT";
  }

  BLECharacteristic *characteristic = entry->service->createCharacteristic(
      BLEUUID(characteristicUuid), properties);
  if (characteristic == nullptr) {
    return "ERROR BLE_CHAR_ADD";
  }
  characteristic->setCallbacks(&entry->callbacks);
  if (description.length() > 0) {
    BLE2901 *descriptor = new BLE2901();
    descriptor->setDescription(description);
    descriptor->setAccessPermissions(ESP_GATT_PERM_READ);
    characteristic->addDescriptor(descriptor);
  }
#if defined(CONFIG_BLUEDROID_ENABLED)
  // Bluedroid uses separate access permissions and an explicit CCCD.
  // NimBLE derives access and creates the CCCD from the property flags itself.
  uint16_t permissions = 0;
  if ((properties & BLECharacteristic::PROPERTY_READ) != 0) {
    permissions |= securityEnabled
                       ? (passkeySecurity ? ESP_GATT_PERM_READ_ENC_MITM
                                          : ESP_GATT_PERM_READ_ENCRYPTED)
                       : ESP_GATT_PERM_READ;
  }
  if ((properties & BLECharacteristic::PROPERTY_WRITE) != 0) {
    permissions |= securityEnabled
                       ? (passkeySecurity ? ESP_GATT_PERM_WRITE_ENC_MITM
                                          : ESP_GATT_PERM_WRITE_ENCRYPTED)
                       : ESP_GATT_PERM_WRITE;
  }
  characteristic->setAccessPermissions(permissions);
  if ((properties & BLECharacteristic::PROPERTY_NOTIFY) != 0) {
    characteristic->addDescriptor(new BLE2902());
  }
#endif
  ++entry->characteristicCount;
  return "OK BLE_CHAR_ADD";
}

const char *ble_char_set(const String &serviceUuid,
                         const String &characteristicUuid,
                         const String &hexValue) {
  const char *error;
  BLECharacteristic *characteristic =
      find_characteristic(serviceUuid, characteristicUuid, error);
  if (characteristic == nullptr) {
    return error;
  }

  const size_t hexLength = hexValue.length();
  if (hexLength == 0 || hexLength % 2 != 0) {
    return "ERROR INVALID_HEX";
  }
  if (hexLength / 2 > MAX_VALUE_LENGTH) {
    return "ERROR VALUE_TOO_LONG";
  }
  uint8_t value[MAX_VALUE_LENGTH];
  for (size_t i = 0; i < hexLength; i += 2) {
    const int high = hex_digit(hexValue[i]);
    const int low = hex_digit(hexValue[i + 1]);
    if (high < 0 || low < 0) {
      return "ERROR INVALID_HEX";
    }
    value[i / 2] = static_cast<uint8_t>((high << 4) | low);
  }
  // Change the value only after the entire payload has been validated.
  characteristic->setValue(value, hexLength / 2);
  return "OK BLE_CHAR_SET";
}

const char *ble_char_notify(const String &serviceUuid,
                            const String &characteristicUuid) {
  const char *error;
  BLECharacteristic *characteristic =
      find_characteristic(serviceUuid, characteristicUuid, error);
  if (characteristic == nullptr) {
    return error;
  }
  if ((characteristic->getProperties() & BLECharacteristic::PROPERTY_NOTIFY) ==
      0) {
    return "ERROR NOTIFY_NOT_SUPPORTED";
  }
  if (!server->isStarted()) {
    return "ERROR BLE_NOT_STARTED";
  }
  if (server->getConnectedCount() == 0) {
    return "ERROR BLE_NOT_CONNECTED";
  }
  if (characteristic->getLength() > MAX_NOTIFICATION_LENGTH) {
    return "ERROR VALUE_TOO_LONG";
  }
  // Arduino's notify() returns void. The phone must have subscribed.
  characteristic->notify();
  return "OK BLE_CHAR_NOTIFY";
}

bool ble_start() {
  if (server == nullptr) {
    Serial.println("BLE not initialized. Call ble_init() first.");
    return false;
  }
  if (!server->isStarted()) {
    if (configurationLocked) {
      Serial.println(
          "Service startup previously failed. Reset ESP32 to retry.");
      return false;
    }
    // Freeze the database before any service becomes visible to a phone.
    configurationLocked = true;
    for (size_t i = 0; i < serviceCount; ++i) {
      if (!services[i].service->start()) {
        Serial.println("Failed to start a BLE service. Reset ESP32 to retry.");
        return false;
      }
    }
    server->start();
    if (!server->isStarted()) {
      return false;
    }
  }
  if (!BLEDevice::getAdvertising()->start()) {
    Serial.println("Failed to start BLE advertising.");
    return false;
  }
  advertising = true;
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
  advertising = false;
  Serial.println("BLE advertising stop requested.");
  return true;
}

const char *ble_state_name() {
  if (server == nullptr) {
    // BLEDevice can initialize without a server; only a reboot clears it.
    return BLEDevice::getInitialized() ? "FAILED" : "UNINIT";
  }
  if (!server->isStarted()) {
    return configurationLocked ? "FAILED" : "READY";
  }
  if (server->getConnectedCount() > 0) {
    return "CONNECTED";
  }
  return advertising ? "ADVERTISING" : "STOPPED";
}
