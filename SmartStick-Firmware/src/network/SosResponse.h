#ifndef SMARTSTICK_SOS_RESPONSE_H
#define SMARTSTICK_SOS_RESPONSE_H

#include <cstddef>

#include "cJSON.h"
#include "telemetry/SosQueue.h"

namespace smartstick {
namespace network {

enum class SosResponse { Stored, NoRecipients, Invalid };

inline bool parseAssignedPerson(const char* response, size_t length, char* personId, char* assignmentId) {
  if (personId == nullptr || assignmentId == nullptr) return false;
  personId[0] = '\0';
  assignmentId[0] = '\0';
  if (response == nullptr) return false;
  const char* end = nullptr;
  cJSON* document = cJSON_ParseWithLengthOpts(response, length + 1, &end, true);
  const cJSON* person = cJSON_GetObjectItemCaseSensitive(document, "assignedPersonId");
  const cJSON* assignment = cJSON_GetObjectItemCaseSensitive(document, "assignmentId");
  const char* value = cJSON_IsString(person) ? person->valuestring : nullptr;
  const char* assignmentValue = cJSON_IsString(assignment) ? assignment->valuestring : nullptr;
  const bool valid = end == response + length && cJSON_IsObject(document) &&
      telemetry::validSosPersonId(value) && telemetry::validSosPersonId(assignmentValue);
  if (valid) {
    std::memcpy(personId, value, telemetry::kSosPersonIdLength + 1);
    std::memcpy(assignmentId, assignmentValue, telemetry::kSosPersonIdLength + 1);
  }
  cJSON_Delete(document);
  return valid;
}

inline SosResponse parseSosResponse(const char* response, size_t length) {
  if (response == nullptr) return SosResponse::Invalid;
  const char* end = nullptr;
  cJSON* document = cJSON_ParseWithLengthOpts(response, length + 1, &end, true);
  const cJSON* received = cJSON_GetObjectItemCaseSensitive(document, "received");
  const cJSON* alertsReceived = cJSON_GetObjectItemCaseSensitive(document, "alertsReceived");
  const cJSON* alertsWithRecipients = cJSON_GetObjectItemCaseSensitive(document, "alertsWithRecipients");
  const bool valid = end == response + length && cJSON_IsObject(document) &&
      cJSON_IsTrue(received) && cJSON_IsNumber(alertsReceived) &&
      alertsReceived->valuedouble == 1 && cJSON_IsNumber(alertsWithRecipients) &&
      (alertsWithRecipients->valuedouble == 0 || alertsWithRecipients->valuedouble == 1);
  const SosResponse result = !valid ? SosResponse::Invalid :
      alertsWithRecipients->valuedouble == 1 ? SosResponse::Stored : SosResponse::NoRecipients;
  cJSON_Delete(document);
  return result;
}

}
}

#endif
