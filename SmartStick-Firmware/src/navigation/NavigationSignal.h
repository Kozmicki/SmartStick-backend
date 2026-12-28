#ifndef SMARTSTICK_NAVIGATION_SIGNAL_H
#define SMARTSTICK_NAVIGATION_SIGNAL_H

#include <atomic>
#include <stdint.h>

#include "navigation/DeviationDetector.h"

namespace smartstick {
namespace navigation {

class NavigationSignal {
 public:
  static_assert(static_cast<uint32_t>(DeviationSide::OnRoute) == 0 &&
                static_cast<uint32_t>(DeviationSide::Left) == 1 &&
                static_cast<uint32_t>(DeviationSide::Right) == 2 &&
                static_cast<uint32_t>(DeviationSide::Unknown) == 3,
                "Navigacijski smjer mora stati u dva bita.");
  explicit NavigationSignal(uint32_t timeoutMs) : command_(0), timeoutMs_(timeoutMs) {}

  void publish(DeviationSide side, uint64_t nowMs) {
    if (side == DeviationSide::OnRoute || timeoutMs_ == 0 || timeoutMs_ > kTimeMask ||
        (side != DeviationSide::Left && side != DeviationSide::Right &&
         side != DeviationSide::Unknown)) {
      clear();
      return;
    }
    const uint32_t time = static_cast<uint32_t>(nowMs) & kTimeMask;
    command_.store((time << 2) | static_cast<uint32_t>(side));
  }

  void clear() { command_.store(0); }

  DeviationSide read(uint64_t nowMs, bool& expired) {
    expired = false;
    uint32_t command = command_.load();
    if (command == 0) return DeviationSide::OnRoute;
    const uint32_t time = static_cast<uint32_t>(nowMs) & kTimeMask;
    if (((time - (command >> 2)) & kTimeMask) >= timeoutMs_) {
      expired = command_.compare_exchange_strong(command, 0);
      return DeviationSide::OnRoute;
    }
    return static_cast<DeviationSide>(command & 3U);
  }

 private:
  // Smjer i vrijeme čuvaju se zajedno radi atomarnog prijenosa između zadataka.
  static const uint32_t kTimeMask = 0x3fffffffU;
  std::atomic<uint32_t> command_;
  uint32_t timeoutMs_;
};

}
}

#endif
