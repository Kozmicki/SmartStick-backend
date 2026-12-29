#ifndef SMARTSTICK_BACKEND_CHECK_SCHEDULE_H
#define SMARTSTICK_BACKEND_CHECK_SCHEDULE_H

#include <cstdint>

#include "telemetry/SosQueue.h"

namespace smartstick {
namespace network {

inline bool backendCheckDue(uint32_t now, uint32_t lastAttemptAt, uint32_t intervalMs, bool attempted) {
  return !attempted || now - lastAttemptAt >= intervalMs;
}

inline void updateBackendCheckAfterSos(telemetry::SosSendResult result, bool& attempted) {
  if (result == telemetry::SosSendResult::ServerAssignmentMismatch) attempted = false;
}

}
}

#endif
