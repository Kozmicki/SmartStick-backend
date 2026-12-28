#ifndef SMARTSTICK_NAVIGATION_STATE_H
#define SMARTSTICK_NAVIGATION_STATE_H

#include "gps/GpsFilter.h"
#include "navigation/DeviationDetector.h"

namespace smartstick {
namespace navigation {

class NavigationState {
 public:
  NavigationState(double smoothingFactor, double maximumAccuracyMeters,
                  double deadZoneMeters)
      : filter_(smoothingFactor, maximumAccuracyMeters),
        detector_(deadZoneMeters),
        routeRevision_(0),
        result_() {}

  bool synchronizeRoute(const RouteManager& route) {
    if (routeRevision_ == route.revision()) return false;
    routeRevision_ = route.revision();
    clear();
    return true;
  }

  bool update(const gps::GpsFix& fix, const RouteManager& route) {
    synchronizeRoute(route);
    gps::GpsFix filtered = {};
    DeviationResult result = {};
    if (!route.hasActiveRoute() || !filter_.update(fix, filtered) ||
        !detector_.evaluate(filtered, route, result)) {
      clear();
      return false;
    }
    result_ = result;
    return true;
  }

  const DeviationResult& result() const { return result_; }

  void reset() { clear(); }

 private:
  void clear() {
    filter_.reset();
    result_ = {};
  }

  gps::GpsFilter filter_;
  DeviationDetector detector_;
  uint32_t routeRevision_;
  DeviationResult result_;
};

}
}

#endif
