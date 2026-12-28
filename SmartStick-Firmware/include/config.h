#ifndef SMARTSTICK_CONFIG_H
#define SMARTSTICK_CONFIG_H

#define SMARTSTICK_FIRMWARE_VERSION "0.1.0"

namespace smartstick {
namespace config {

constexpr char kFirmwareVersion[] = SMARTSTICK_FIRMWARE_VERSION;
constexpr unsigned long kSerialBaudRate = 115200UL;
constexpr unsigned long kStatusIntervalMs = 5000UL;

}
}

#endif
