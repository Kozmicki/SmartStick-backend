#ifndef SMARTSTICK_LATEST_LOCATION_H
#define SMARTSTICK_LATEST_LOCATION_H

#include "gps/GpsFix.h"

namespace smartstick {
namespace telemetry {

enum class SendResult { NothingToSend, Sent, Failed };

class LatestLocation {
 public:
  LatestLocation() : latest_(), pending_(false) {}

  void update(const gps::GpsFix& fix) {
    latest_ = fix;
    pending_ = true;
  }

  bool hasPending() const { return pending_; }

  template <typename Sender>
  SendResult send(bool ready, Sender& sender, gps::GpsFix& sentFix) {
    if (!ready || !pending_) {
      return SendResult::NothingToSend;
    }
    if (!sender.sendLocation(latest_)) {
      return SendResult::Failed;
    }
    sentFix = latest_;
    pending_ = false;
    return SendResult::Sent;
  }

 private:
  gps::GpsFix latest_;
  bool pending_;
};

}
}

#endif
