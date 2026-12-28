#include "GPSManager.h"

#include "esp_timer.h"

namespace smartstick {
namespace gps {

GPSManager::GPSManager(GPSSimulator& simulator)
    : simulator_(simulator), started_(false) {}

bool GPSManager::begin() {
  started_ = simulator_.begin(static_cast<uint32_t>(esp_timer_get_time() / 1000));
  return started_;
}

bool GPSManager::poll(GpsFix& fix) {
  return started_ &&
      simulator_.nextFix(static_cast<uint32_t>(esp_timer_get_time() / 1000), fix);
}

bool GPSManager::isFinished() const {
  return started_ && simulator_.isFinished();
}

}
}
