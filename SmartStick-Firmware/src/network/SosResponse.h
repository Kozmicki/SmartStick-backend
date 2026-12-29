#ifndef SMARTSTICK_SOS_RESPONSE_H
#define SMARTSTICK_SOS_RESPONSE_H

#include <cstddef>

#include "cJSON.h"

namespace smartstick {
namespace network {

inline bool validSosResponse(const char* response, size_t length) {
  if (response == nullptr) return false;
  const char* end = nullptr;
  cJSON* document = cJSON_ParseWithLengthOpts(response, length + 1, &end, true);
  const cJSON* received = cJSON_GetObjectItemCaseSensitive(document, "received");
  const cJSON* alertsReceived = cJSON_GetObjectItemCaseSensitive(document, "alertsReceived");
  const bool accepted = end == response + length && cJSON_IsObject(document) &&
      cJSON_IsTrue(received) && cJSON_IsNumber(alertsReceived) &&
      alertsReceived->valuedouble == 1;
  cJSON_Delete(document);
  return accepted;
}

}
}

#endif
