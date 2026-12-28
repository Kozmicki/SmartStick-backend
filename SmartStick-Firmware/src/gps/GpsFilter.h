#ifndef SMARTSTICK_GPS_FILTER_H
#define SMARTSTICK_GPS_FILTER_H

#include "gps/GpsFix.h"

namespace smartstick {
namespace gps {

class GpsFilter {
 public:
  GpsFilter(double smoothingFactor, double maximumAccuracyMeters);

  bool update(const GpsFix& input, GpsFix& output);
  void reset();

 private:
  double smoothingFactor_;
  double maximumAccuracyMeters_;
  GpsFix lastFilteredFix_;
  bool configured_;
  bool hasFilteredFix_;
};

}
}

#endif
