#ifndef SMARTSTICK_DEVIATION_DETECTOR_H
#define SMARTSTICK_DEVIATION_DETECTOR_H

#include "gps/GpsFix.h"
#include "navigation/RouteManager.h"

namespace smartstick {
namespace navigation {

enum class DeviationSide {
  OnRoute,
  Left,
  Right,
  Unknown
};

struct DeviationResult {
  double distanceMeters;
  double deadZoneMeters;
  bool outsideDeadZone;
  DeviationSide side;
};

class DeviationDetector {
 public:
  explicit DeviationDetector(double deadZoneMeters);

  bool evaluate(const gps::GpsFix& fix, const RouteManager& route,
                DeviationResult& result) const;

 private:
  double deadZoneMeters_;
  bool configured_;
};

}
}

#endif
