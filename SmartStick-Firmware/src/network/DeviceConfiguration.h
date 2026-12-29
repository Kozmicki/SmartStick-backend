#ifndef SMARTSTICK_DEVICE_CONFIGURATION_H
#define SMARTSTICK_DEVICE_CONFIGURATION_H

#include <cstddef>
#include <cstdint>

#include "cJSON.h"

namespace smartstick {
namespace network {

inline bool parseSensorInterval(const char* response, size_t length, uint32_t& intervalMs) {
  if (response == nullptr) return false;
  const char* end = nullptr;
  cJSON* document = cJSON_ParseWithLengthOpts(response, length + 1, &end, true);
  const cJSON* configuration = cJSON_GetObjectItemCaseSensitive(document, "configuration");
  const cJSON* telemetry = cJSON_GetObjectItemCaseSensitive(configuration, "telemetryIntervalSeconds");
  const cJSON* gps = cJSON_GetObjectItemCaseSensitive(configuration, "gpsIntervalSeconds");
  const cJSON* sensors = cJSON_GetObjectItemCaseSensitive(configuration, "sensorIntervalSeconds");
  const bool valid = end == response + length && cJSON_IsObject(document) &&
      cJSON_IsObject(configuration) &&
      cJSON_IsNumber(telemetry) && telemetry->valuedouble == telemetry->valueint &&
      telemetry->valueint >= 15 && telemetry->valueint <= 90 &&
      cJSON_IsNumber(gps) && gps->valuedouble == gps->valueint &&
      gps->valueint >= telemetry->valueint && gps->valueint <= 3600 &&
      cJSON_IsNumber(sensors) && sensors->valuedouble == sensors->valueint &&
      sensors->valueint >= telemetry->valueint && sensors->valueint <= 3600;
  if (valid) intervalMs = static_cast<uint32_t>(sensors->valueint) * 1000U;
  cJSON_Delete(document);
  return valid;
}

}
}

#endif
