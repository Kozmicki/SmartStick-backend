#ifndef SMARTSTICK_GPS_SIMULATOR_H
#define SMARTSTICK_GPS_SIMULATOR_H

#include <stdint.h>

#include "gps/GpsFix.h"

namespace smartstick {
namespace gps {

class GPSSimulator {
 public:
  GPSSimulator(double startLatitude, double startLongitude,
               double endLatitude, double endLongitude,
               double stepMeters, uint32_t intervalMs,
               double accuracyMeters);

  bool begin(uint32_t nowMs);
  bool nextFix(uint32_t nowMs, GpsFix& fix);
  bool isFinished() const;

 private:
  double startLatitude_;
  double startLongitude_;
  double endLatitude_;
  double endLongitude_;
  double stepMeters_;
  uint32_t intervalMs_;
  double accuracyMeters_;
  double distanceMeters_;
  double initialBearingRadians_;
  double progressMeters_;
  double lastProgressMeters_;
  uint32_t startedAtMs_;
  uint32_t lastFixAtMs_;
  bool initialized_;
  bool firstFixPending_;
  bool finished_;
};

}
}

#endif
