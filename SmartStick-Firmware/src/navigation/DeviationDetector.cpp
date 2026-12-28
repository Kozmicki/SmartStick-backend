#include "DeviationDetector.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace {

const double kMetersPerDegree = 111320.0;
const double kDegreesToRadians = 0.017453292519943295;
const double kSideEpsilon = 0.000001;

bool validFix(const smartstick::gps::GpsFix& fix) {
  const bool validSource = fix.source == smartstick::gps::GpsFixSource::Device ||
      fix.source == smartstick::gps::GpsFixSource::Simulation;
  return validSource &&
      std::isfinite(fix.latitude) && fix.latitude >= -90.0 && fix.latitude <= 90.0 &&
      std::isfinite(fix.longitude) && fix.longitude >= -180.0 && fix.longitude <= 180.0 &&
      std::isfinite(fix.accuracyMeters) && fix.accuracyMeters >= 0.0 &&
      fix.accuracyMeters <= 100000.0;
}

}

namespace smartstick {
namespace navigation {

DeviationDetector::DeviationDetector(double deadZoneMeters)
    : deadZoneMeters_(deadZoneMeters),
      configured_(std::isfinite(deadZoneMeters) && deadZoneMeters >= 0.0) {}

bool DeviationDetector::evaluate(const gps::GpsFix& fix, const RouteManager& route,
                                 DeviationResult& result) const {
  if (!configured_ || !validFix(fix) || !route.hasActiveRoute()) {
    return false;
  }

  const double latitudeScale = kMetersPerDegree;
  const double longitudeScale = kMetersPerDegree *
      std::max(0.000001, std::cos(fix.latitude * kDegreesToRadians));
  double closestDistance = std::numeric_limits<double>::infinity();
  double closestCrossProduct = 0.0;

  for (size_t index = 1; index < route.pointCount(); ++index) {
    const RoutePoint* from = route.pointAt(index - 1);
    const RoutePoint* to = route.pointAt(index);
    if (from == nullptr || to == nullptr) {
      return false;
    }
    const double fromX = (from->longitude - fix.longitude) * longitudeScale;
    const double fromY = (from->latitude - fix.latitude) * latitudeScale;
    const double toX = (to->longitude - fix.longitude) * longitudeScale;
    const double toY = (to->latitude - fix.latitude) * latitudeScale;
    const double segmentX = toX - fromX;
    const double segmentY = toY - fromY;
    const double segmentLengthSquared = segmentX * segmentX + segmentY * segmentY;
    const double fraction = segmentLengthSquared > 0.0
        ? std::max(0.0, std::min(1.0,
            -(fromX * segmentX + fromY * segmentY) / segmentLengthSquared))
        : 0.0;
    const double closestX = fromX + fraction * segmentX;
    const double closestY = fromY + fraction * segmentY;
    const double distance = std::hypot(closestX, closestY);
    if (distance < closestDistance) {
      closestDistance = distance;
      closestCrossProduct = segmentX * -fromY - segmentY * -fromX;
    }
  }

  if (!std::isfinite(closestDistance)) {
    return false;
  }

  result.distanceMeters = closestDistance;
  result.deadZoneMeters = std::max(deadZoneMeters_, fix.accuracyMeters);
  result.outsideDeadZone = closestDistance > result.deadZoneMeters;
  if (!result.outsideDeadZone) {
    result.side = DeviationSide::OnRoute;
  } else if (closestCrossProduct > kSideEpsilon) {
    result.side = DeviationSide::Left;
  } else if (closestCrossProduct < -kSideEpsilon) {
    result.side = DeviationSide::Right;
  } else {
    result.side = DeviationSide::Unknown;
  }
  return true;
}

}
}
