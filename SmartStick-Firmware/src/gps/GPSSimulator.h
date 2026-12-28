#ifndef SMARTSTICK_GPS_SIMULATOR_H
#define SMARTSTICK_GPS_SIMULATOR_H

#include <stdint.h>

#include "gps/GpsFix.h"
#include "navigation/RouteManager.h"

namespace smartstick {
namespace gps {

class GPSSimulator {
 public:
  GPSSimulator(const navigation::RouteManager& route, double startLatitude, double startLongitude,
               double stepMeters, uint32_t intervalMs,
               double accuracyMeters);

  bool begin(uint32_t nowMs);
  bool nextFix(uint32_t nowMs, GpsFix& fix);
  bool isFinished() const;

 private:
  const navigation::RouteManager& route_;
  double startLatitude_;
  double startLongitude_;
  double stepMeters_;
  uint32_t intervalMs_;
  double accuracyMeters_;
  double latitude_;
  double longitude_;
  double segmentProgressMeters_;
  size_t segmentIndex_;
  uint32_t routeRevision_;
  uint32_t lastFixAtMs_;
  bool initialized_;
  bool firstFixPending_;
  bool finished_;
};

}
}

#endif
