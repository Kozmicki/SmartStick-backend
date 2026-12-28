#ifndef SMARTSTICK_DEVICE_IDENTITY_H
#define SMARTSTICK_DEVICE_IDENTITY_H

namespace smartstick {
namespace identity {

class DeviceIdentity {
 public:
  DeviceIdentity();

  bool begin();
  bool resetForService();
  bool isInitialized() const;
  const char* deviceId() const;
  const char* serialNumber() const;

  static bool isValidIdentifier(const char* identifier);

 private:
  char deviceId_[33];
  char serialNumber_[33];
  bool initialized_;
};

}
}

#endif
