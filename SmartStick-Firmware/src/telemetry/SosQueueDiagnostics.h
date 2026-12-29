#ifndef SMARTSTICK_SOS_QUEUE_DIAGNOSTICS_H
#define SMARTSTICK_SOS_QUEUE_DIAGNOSTICS_H

#include <cstdio>

#include "telemetry/SosQueue.h"

namespace smartstick {
namespace telemetry {

class SosQueueDiagnostics {
 public:
  SosQueueDiagnostics() : initialized_(false), previousState_(SosHeadState::Unavailable), previousCount_(0) {}

  template <typename Queue, typename Logger>
  void report(const Queue& queue, Logger& logger) {
    const SosHeadState state = queue.headState();
    const size_t count = queue.count();
    if (initialized_ && state == previousState_ &&
        (state == SosHeadState::Unavailable || count == previousCount_)) return;
    initialized_ = true;
    previousState_ = state;
    previousCount_ = count;
    const char* stateMessage = nullptr;
    switch (state) {
      case SosHeadState::Unavailable:
        logger.error("SOS red nije dostupan; broj događaja nije pouzdan.");
        break;
      case SosHeadState::Empty:
        logger.info("SOS red je prazan; spremnost SOS-a nije potvrđena.");
        break;
      case SosHeadState::Unbound:
        stateMessage = "najstariji događaj nema potvrđenu dodjelu i blokira red";
        break;
      case SosHeadState::Unconfirmed:
        stateMessage = "trenutačna dodjela nije potvrđena; najstariji događaj je blokiran";
        break;
      case SosHeadState::AssignmentMismatch:
        stateMessage = "najstariji događaj pripada drugoj dodjeli i blokira red";
        break;
      case SosHeadState::Pending:
        stateMessage = "najstariji događaj čeka potvrdu pohrane; isporuka nije potvrđena";
        break;
    }
    if (stateMessage != nullptr) {
      char message[192];
      const int length = std::snprintf(message, sizeof(message), "SOS red: %u %s; %s.",
                                       static_cast<unsigned int>(count),
                                       count == 1 ? "događaj" : "događaja", stateMessage);
      if (length < 0 || static_cast<size_t>(length) >= sizeof(message)) {
        logger.error("Stanje SOS reda nije moguće prikazati.");
        return;
      }
      logger.warning(message);
      if (count == kMaxPendingSosEvents) {
        logger.error("SOS red je pun; novi događaj nije moguće spremiti.");
      }
    }
  }

 private:
  bool initialized_;
  SosHeadState previousState_;
  size_t previousCount_;
};

}
}

#endif
