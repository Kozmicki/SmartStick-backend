#ifndef SMARTSTICK_CONFIG_H
#define SMARTSTICK_CONFIG_H

#include <stdint.h>

#define SMARTSTICK_FIRMWARE_VERSION "0.1.0"

#if defined(__has_include)
#if __has_include("secrets.h")
#include "secrets.h"
#endif
#if __has_include("pan_target.local.h")
#include "pan_target.local.h"
#endif
#endif

#ifndef SMARTSTICK_WIFI_PRIMARY_SSID
#define SMARTSTICK_WIFI_PRIMARY_SSID ""
#endif

#ifndef SMARTSTICK_WIFI_PRIMARY_PASSWORD
#define SMARTSTICK_WIFI_PRIMARY_PASSWORD ""
#endif

#ifndef SMARTSTICK_WIFI_HOTSPOT_SSID
#define SMARTSTICK_WIFI_HOTSPOT_SSID ""
#endif

#ifndef SMARTSTICK_WIFI_HOTSPOT_PASSWORD
#define SMARTSTICK_WIFI_HOTSPOT_PASSWORD ""
#endif

#ifndef SMARTSTICK_BACKEND_HOST
#define SMARTSTICK_BACKEND_HOST ""
#endif

#ifndef SMARTSTICK_BACKEND_PORT
#define SMARTSTICK_BACKEND_PORT 3000
#endif

#ifndef SMARTSTICK_DEVICE_TOKEN
#define SMARTSTICK_DEVICE_TOKEN ""
#endif

#ifndef SMARTSTICK_PAN_TARGET_NAME
#define SMARTSTICK_PAN_TARGET_NAME ""
#endif

#ifndef SMARTSTICK_VIBRATION_SIMULATION
#define SMARTSTICK_VIBRATION_SIMULATION 1
#endif

#ifndef SMARTSTICK_MICROPHONE_SIMULATION
#define SMARTSTICK_MICROPHONE_SIMULATION 1
#endif

#ifndef SMARTSTICK_EXPERIMENTAL_VOICE_ENABLED
#define SMARTSTICK_EXPERIMENTAL_VOICE_ENABLED 0
#endif

namespace smartstick {
namespace config {

constexpr char kFirmwareVersion[] = SMARTSTICK_FIRMWARE_VERSION;
constexpr unsigned long kSerialBaudRate = 115200UL;
constexpr unsigned long kStatusIntervalMs = 5000UL;
constexpr unsigned long kNetworkConnectTimeoutMs = 15000UL;
constexpr unsigned long kNetworkRetryDelayMs = 5000UL;
constexpr unsigned long kBackendCheckIntervalMs = 30000UL;
constexpr unsigned long kSosRetryIntervalMs = 5000UL;
constexpr unsigned long kSimulatedSensorsIntervalMs = 60000UL;
constexpr unsigned long kBackendTimeoutMs = 5000UL;
constexpr unsigned long kNavigationRouteCheckIntervalMs = 30000UL;
constexpr double kGpsFilterSmoothingFactor = 0.35;
constexpr double kGpsFilterMaximumAccuracyMeters = 100.0;
constexpr double kRouteDeviationDeadZoneMeters = 5.0;
constexpr double kGpsSimulationStartLatitude = 43.0487369;
constexpr double kGpsSimulationStartLongitude = 17.434525;
constexpr double kGpsSimulationStepMeters = 15.0;
constexpr unsigned long kGpsSimulationIntervalMs = 1000UL;
constexpr uint32_t kGpsSimulationNavigationTimeoutMs = 3 * kGpsSimulationIntervalMs;
constexpr double kGpsSimulationAccuracyMeters = 5.0;
constexpr bool kVibrationSimulationEnabled = SMARTSTICK_VIBRATION_SIMULATION != 0;
constexpr unsigned long kVibrationPulsePeriodMs = 600UL;
constexpr unsigned long kVibrationPulseOnMs = 250UL;
constexpr uint8_t kVibrationPwmFrequencyHz = 200;
constexpr uint8_t kVibrationPwmResolutionBits = 8;
constexpr uint8_t kVibrationActiveDuty = 180;
constexpr bool kMicrophoneSimulationEnabled = SMARTSTICK_MICROPHONE_SIMULATION != 0;
constexpr bool kExperimentalVoiceEnabled = SMARTSTICK_EXPERIMENTAL_VOICE_ENABLED != 0;
constexpr uint32_t kVoiceCommandTimeoutMs = 125000UL;
constexpr uint32_t kMicrophoneTaskStackBytes = 16384UL;
constexpr char kPrimaryWifiSsid[] = SMARTSTICK_WIFI_PRIMARY_SSID;
constexpr char kPrimaryWifiPassword[] = SMARTSTICK_WIFI_PRIMARY_PASSWORD;
constexpr char kHotspotWifiSsid[] = SMARTSTICK_WIFI_HOTSPOT_SSID;
constexpr char kHotspotWifiPassword[] = SMARTSTICK_WIFI_HOTSPOT_PASSWORD;
constexpr char kBackendHost[] = SMARTSTICK_BACKEND_HOST;
constexpr unsigned int kBackendPort = SMARTSTICK_BACKEND_PORT;
constexpr char kDeviceToken[] = SMARTSTICK_DEVICE_TOKEN;
constexpr char kPanTargetName[] = SMARTSTICK_PAN_TARGET_NAME;

}
}

#endif
