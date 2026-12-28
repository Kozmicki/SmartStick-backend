#include "DeviceIdentity.h"

#include <Preferences.h>
#include <esp_mac.h>
#include <esp_random.h>

#include <cassert>
#include <cstring>
#include <iostream>

namespace {

void assertValidPair(const smartstick::identity::DeviceIdentity& identity) {
  assert(identity.isInitialized());
  assert(smartstick::identity::DeviceIdentity::isValidIdentifier(identity.deviceId()));
  assert(smartstick::identity::DeviceIdentity::isValidIdentifier(identity.serialNumber()));
  assert(std::strcmp(identity.deviceId(), identity.serialNumber()) != 0);

  const uint8_t* mac = testMacAddress();
  const char hex[] = "0123456789ABCDEF";
  char expectedPrefix[13] = {};
  for (size_t index = 0; index < 6; ++index) {
    expectedPrefix[index * 2] = hex[mac[index] >> 4];
    expectedPrefix[index * 2 + 1] = hex[mac[index] & 0x0F];
  }
  assert(std::strncmp(identity.deviceId(), expectedPrefix, 12) == 0);
  assert(std::strncmp(identity.serialNumber(), expectedPrefix, 12) == 0);
}

}

int main() {
  Preferences::resetForTests();
  resetEspRandomForTests();

  smartstick::identity::DeviceIdentity firstBoot;
  assert(firstBoot.begin());
  assertValidPair(firstBoot);
  char savedDeviceId[33] = {};
  char savedSerialNumber[33] = {};
  std::memcpy(savedDeviceId, firstBoot.deviceId(), sizeof(savedDeviceId));
  std::memcpy(savedSerialNumber, firstBoot.serialNumber(), sizeof(savedSerialNumber));

  smartstick::identity::DeviceIdentity afterRestart;
  assert(afterRestart.begin());
  assertValidPair(afterRestart);
  assert(std::strcmp(afterRestart.deviceId(), savedDeviceId) == 0);
  assert(std::strcmp(afterRestart.serialNumber(), savedSerialNumber) == 0);

  assert(afterRestart.resetForService());
  assertValidPair(afterRestart);
  assert(std::strcmp(afterRestart.deviceId(), savedDeviceId) != 0);
  assert(std::strcmp(afterRestart.serialNumber(), savedSerialNumber) != 0);

  Preferences::setValueForTests("smartstick", "identity", "neispravan-zapis");
  smartstick::identity::DeviceIdentity recovered;
  assert(recovered.begin());
  assertValidPair(recovered);

  Preferences::setValueForTests(
      "smartstick", "identity",
      "000000000000AAAAAAAAAAAAAAAAAAAA:000000000000BBBBBBBBBBBBBBBBBBBB");
  smartstick::identity::DeviceIdentity recoveredFromOtherDevice;
  assert(recoveredFromOtherDevice.begin());
  assertValidPair(recoveredFromOtherDevice);

  Preferences::resetForTests();
  Preferences::setWriteFailureForTests(true);
  smartstick::identity::DeviceIdentity unavailable;
  assert(!unavailable.begin());
  assert(!unavailable.isInitialized());
  assert(unavailable.deviceId() == nullptr);
  assert(unavailable.serialNumber() == nullptr);

  assert(!smartstick::identity::DeviceIdentity::isValidIdentifier(nullptr));
  assert(!smartstick::identity::DeviceIdentity::isValidIdentifier("abcdef0123456789abcdef0123456789"));
  assert(!smartstick::identity::DeviceIdentity::isValidIdentifier("ABCDEF0123456789ABCDEF012345678G"));
  assert(!smartstick::identity::DeviceIdentity::isValidIdentifier("ABCDEF0123456789ABCDEF012345678"));

  std::cout << "Svi host testovi identiteta uređaja su prošli.\n";
  return 0;
}
