#ifndef SMARTSTICK_SOS_RETRY_SCHEDULE_H
#define SMARTSTICK_SOS_RETRY_SCHEDULE_H

#include <cstdint>

#include "telemetry/SosQueue.h"

namespace smartstick {
namespace telemetry {

inline bool sosRetryDue(SosHeadState state, uint32_t now, uint32_t lastAttemptAt,
                        uint32_t intervalMs, bool attempted) {
  return state == SosHeadState::Pending &&
      (!attempted || now - lastAttemptAt >= intervalMs);
}

}
}

#endif
