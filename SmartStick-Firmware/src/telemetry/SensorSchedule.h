#ifndef SMARTSTICK_SENSOR_SCHEDULE_H
#define SMARTSTICK_SENSOR_SCHEDULE_H

#include <cstdint>

namespace smartstick {
namespace telemetry {

class SensorSchedule {
 public:
  explicit SensorSchedule(uint32_t intervalMs)
      : intervalMs_(intervalMs), lastAttemptAt_(0), attempted_(false) {}

  bool due(uint32_t now) const {
    return !attempted_ || now - lastAttemptAt_ >= intervalMs_;
  }
  void recordAttempt(uint32_t now) {
    lastAttemptAt_ = now;
    attempted_ = true;
  }
  void reset() { attempted_ = false; }
  uint32_t intervalMs() const { return intervalMs_; }
  void setIntervalMs(uint32_t intervalMs) { intervalMs_ = intervalMs; }

 private:
  uint32_t intervalMs_;
  uint32_t lastAttemptAt_;
  bool attempted_;
};

}
}

#endif
