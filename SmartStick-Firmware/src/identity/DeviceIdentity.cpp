#include "DeviceIdentity.h"

#include <Preferences.h>
#include <esp_mac.h>
#include <esp_random.h>

#include <cstring>

namespace {

const char kStorageNamespace[] = "smartstick";
const char kIdentityKey[] = "identity";
const char kHexDigits[] = "0123456789ABCDEF";
const size_t kIdentifierLength = 32;
const size_t kMacPrefixLength = 12;
const size_t kRandomSuffixLength = 10;
const size_t kSerializedLength = kIdentifierLength * 2 + 1;
const size_t kSerializedBufferSize = kSerializedLength + 1;

bool readMacPrefix(char* prefix) {
  uint8_t mac[6];
  if (esp_read_mac(mac, ESP_MAC_WIFI_STA) != ESP_OK) {
    return false;
  }

  bool allZero = true;
  bool allOnes = true;
  for (size_t index = 0; index < sizeof(mac); ++index) {
    allZero = allZero && mac[index] == 0;
    allOnes = allOnes && mac[index] == 0xFF;
    prefix[index * 2] = kHexDigits[mac[index] >> 4];
    prefix[index * 2 + 1] = kHexDigits[mac[index] & 0x0F];
  }
  prefix[kMacPrefixLength] = '\0';
  return !allZero && !allOnes;
}

void generateIdentifier(const char* macPrefix, char* identifier) {
  uint8_t randomSuffix[kRandomSuffixLength];
  esp_fill_random(randomSuffix, sizeof(randomSuffix));

  std::memcpy(identifier, macPrefix, kMacPrefixLength);
  for (size_t index = 0; index < sizeof(randomSuffix); ++index) {
    identifier[kMacPrefixLength + index * 2] = kHexDigits[randomSuffix[index] >> 4];
    identifier[kMacPrefixLength + index * 2 + 1] = kHexDigits[randomSuffix[index] & 0x0F];
  }
  identifier[kIdentifierLength] = '\0';
}

bool matchesMacPrefix(const char* identifier, const char* macPrefix) {
  return std::strncmp(identifier, macPrefix, kMacPrefixLength) == 0;
}

bool parseStoredIdentity(const char* stored, size_t storedLength,
                         const char* macPrefix, char* deviceId, char* serialNumber) {
  if (storedLength != kSerializedBufferSize || stored[kIdentifierLength] != ':' ||
      stored[kSerializedLength] != '\0') {
    return false;
  }

  std::memcpy(deviceId, stored, kIdentifierLength);
  deviceId[kIdentifierLength] = '\0';
  std::memcpy(serialNumber, stored + kIdentifierLength + 1, kIdentifierLength);
  serialNumber[kIdentifierLength] = '\0';

  return smartstick::identity::DeviceIdentity::isValidIdentifier(deviceId) &&
      smartstick::identity::DeviceIdentity::isValidIdentifier(serialNumber) &&
      std::strcmp(deviceId, serialNumber) != 0 &&
      matchesMacPrefix(deviceId, macPrefix) &&
      matchesMacPrefix(serialNumber, macPrefix);
}

}

namespace smartstick {
namespace identity {

DeviceIdentity::DeviceIdentity()
    : deviceId_{0}, serialNumber_{0}, initialized_(false) {}

bool DeviceIdentity::begin() {
  if (initialized_) {
    return true;
  }

  deviceId_[0] = '\0';
  serialNumber_[0] = '\0';

  char macPrefix[kMacPrefixLength + 1] = {};
  if (!readMacPrefix(macPrefix)) {
    return false;
  }

  Preferences preferences;
  if (!preferences.begin(kStorageNamespace, false)) {
    return false;
  }

  char stored[kSerializedBufferSize] = {};
  char storedDeviceId[kIdentifierLength + 1] = {};
  char storedSerialNumber[kIdentifierLength + 1] = {};
  const size_t storedLength = preferences.isKey(kIdentityKey)
      ? preferences.getString(kIdentityKey, stored, sizeof(stored))
      : 0;

  if (parseStoredIdentity(stored, storedLength, macPrefix, storedDeviceId, storedSerialNumber)) {
    std::memcpy(deviceId_, storedDeviceId, sizeof(deviceId_));
    std::memcpy(serialNumber_, storedSerialNumber, sizeof(serialNumber_));
    preferences.end();
    initialized_ = true;
    return true;
  }

  if (preferences.isKey(kIdentityKey) && !preferences.remove(kIdentityKey)) {
    preferences.end();
    return false;
  }

  char newDeviceId[kIdentifierLength + 1] = {};
  char newSerialNumber[kIdentifierLength + 1] = {};
  generateIdentifier(macPrefix, newDeviceId);
  generateIdentifier(macPrefix, newSerialNumber);
  if (std::strcmp(newDeviceId, newSerialNumber) == 0) {
    newSerialNumber[kIdentifierLength - 1] =
        newSerialNumber[kIdentifierLength - 1] == 'F' ? '0' : newSerialNumber[kIdentifierLength - 1] + 1;
  }

  char serialized[kSerializedBufferSize] = {};
  std::memcpy(serialized, newDeviceId, kIdentifierLength);
  serialized[kIdentifierLength] = ':';
  std::memcpy(serialized + kIdentifierLength + 1, newSerialNumber, kIdentifierLength);
  serialized[kSerializedLength] = '\0';

  const bool saved = preferences.putString(kIdentityKey, serialized) == kSerializedLength;
  preferences.end();
  if (!saved) {
    return false;
  }

  std::memcpy(deviceId_, newDeviceId, sizeof(deviceId_));
  std::memcpy(serialNumber_, newSerialNumber, sizeof(serialNumber_));
  initialized_ = true;
  return true;
}

bool DeviceIdentity::resetForService() {
  initialized_ = false;
  deviceId_[0] = '\0';
  serialNumber_[0] = '\0';

  Preferences preferences;
  if (!preferences.begin(kStorageNamespace, false)) {
    return false;
  }

  const bool removed = !preferences.isKey(kIdentityKey) || preferences.remove(kIdentityKey);
  preferences.end();
  return removed && begin();
}

bool DeviceIdentity::isInitialized() const {
  return initialized_;
}

const char* DeviceIdentity::deviceId() const {
  return initialized_ ? deviceId_ : nullptr;
}

const char* DeviceIdentity::serialNumber() const {
  return initialized_ ? serialNumber_ : nullptr;
}

bool DeviceIdentity::isValidIdentifier(const char* identifier) {
  if (identifier == nullptr) {
    return false;
  }

  for (size_t index = 0; index < kIdentifierLength; ++index) {
    const char value = identifier[index];
    if (!((value >= '0' && value <= '9') || (value >= 'A' && value <= 'F'))) {
      return false;
    }
  }
  return identifier[kIdentifierLength] == '\0';
}

}
}
