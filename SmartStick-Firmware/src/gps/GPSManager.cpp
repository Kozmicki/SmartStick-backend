#include "GPSManager.h"

#include <Arduino.h>

namespace smartstick {
namespace gps {

GPSManager::GPSManager(GPSSimulator& simulator)
    : simulator_(simulator), started_(false) {}

bool GPSManager::begin() {
  started_ = simulator_.begin(static_cast<uint32_t>(millis()));
  return started_;
}

bool GPSManager::poll(GpsFix& fix) {
  return started_ && simulator_.nextFix(static_cast<uint32_t>(millis()), fix);
}

bool GPSManager::isFinished() const {
  return started_ && simulator_.isFinished();
}

}
}
