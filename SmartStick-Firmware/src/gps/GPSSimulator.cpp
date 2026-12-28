#include "GPSSimulator.h"

#include <algorithm>
#include <cmath>

namespace {

const double kEarthRadiusMeters = 6371000.0;
const double kDegreesToRadians = 0.017453292519943295;
const double kRadiansToDegrees = 57.29577951308232;
const double kPi = 3.14159265358979323846;
const uint32_t kIdleIntervalMs = 30000;
const uint32_t kMinimumFixIntervalMs = 100;
const double kMinimumSegmentMeters = 0.001;

bool validCoordinate(double latitude, double longitude) {
  return std::isfinite(latitude) && std::isfinite(longitude) &&
      latitude >= -90.0 && latitude <= 90.0 &&
      longitude >= -180.0 && longitude <= 180.0;
}

double distanceBetween(double latitude1, double longitude1,
                       double latitude2, double longitude2) {
  const double latitude1Radians = latitude1 * kDegreesToRadians;
  const double latitude2Radians = latitude2 * kDegreesToRadians;
  const double latitudeDelta = (latitude2 - latitude1) * kDegreesToRadians;
  const double longitudeDelta = (longitude2 - longitude1) * kDegreesToRadians;
  const double latitudeTerm = std::sin(latitudeDelta / 2.0);
  const double longitudeTerm = std::sin(longitudeDelta / 2.0);
  const double haversine = latitudeTerm * latitudeTerm +
      std::cos(latitude1Radians) * std::cos(latitude2Radians) *
      longitudeTerm * longitudeTerm;
  const double centralAngle = 2.0 * std::atan2(
      std::sqrt(haversine), std::sqrt(std::max(0.0, 1.0 - haversine)));
  return kEarthRadiusMeters * centralAngle;
}

double initialBearing(double latitude1, double longitude1,
                      double latitude2, double longitude2) {
  const double latitude1Radians = latitude1 * kDegreesToRadians;
  const double latitude2Radians = latitude2 * kDegreesToRadians;
  const double longitudeDelta = (longitude2 - longitude1) * kDegreesToRadians;
  return std::atan2(
      std::sin(longitudeDelta) * std::cos(latitude2Radians),
      std::cos(latitude1Radians) * std::sin(latitude2Radians) -
          std::sin(latitude1Radians) * std::cos(latitude2Radians) *
          std::cos(longitudeDelta));
}

void coordinateAtDistance(double startLatitude, double startLongitude,
                          double bearingRadians, double distanceMeters,
                          double& latitude, double& longitude) {
  const double latitude1 = startLatitude * kDegreesToRadians;
  const double longitude1 = startLongitude * kDegreesToRadians;
  const double angularDistance = distanceMeters / kEarthRadiusMeters;
  const double latitude2 = std::asin(
      std::sin(latitude1) * std::cos(angularDistance) +
      std::cos(latitude1) * std::sin(angularDistance) * std::cos(bearingRadians));
  double longitude2 = longitude1 + std::atan2(
      std::sin(bearingRadians) * std::sin(angularDistance) * std::cos(latitude1),
      std::cos(angularDistance) - std::sin(latitude1) * std::sin(latitude2));

  while (longitude2 > kPi) {
    longitude2 -= 2.0 * kPi;
  }
  while (longitude2 < -kPi) {
    longitude2 += 2.0 * kPi;
  }

  latitude = latitude2 * kRadiansToDegrees;
  longitude = longitude2 * kRadiansToDegrees;
}

}

namespace smartstick {
namespace gps {

GPSSimulator::GPSSimulator(const navigation::RouteManager& route,
                           double startLatitude, double startLongitude,
                           double stepMeters, uint32_t intervalMs,
                           double accuracyMeters)
    : route_(route),
      startLatitude_(startLatitude),
      startLongitude_(startLongitude),
      stepMeters_(stepMeters),
      intervalMs_(intervalMs),
      accuracyMeters_(accuracyMeters),
      latitude_(startLatitude),
      longitude_(startLongitude),
      segmentProgressMeters_(0.0),
      segmentIndex_(1),
      routeRevision_(0),
      lastFixAtMs_(0),
      initialized_(false),
      firstFixPending_(true),
      finished_(false) {}

bool GPSSimulator::begin(uint32_t nowMs) {
  initialized_ = false;
  finished_ = false;
  firstFixPending_ = true;
  latitude_ = startLatitude_;
  longitude_ = startLongitude_;
  segmentProgressMeters_ = 0.0;
  segmentIndex_ = 1;

  if (!validCoordinate(startLatitude_, startLongitude_) ||
      !std::isfinite(stepMeters_) || stepMeters_ <= 0.0 ||
      intervalMs_ == 0 ||
      !std::isfinite(accuracyMeters_) || accuracyMeters_ < 0.0) {
    return false;
  }

  routeRevision_ = route_.revision();
  if (route_.hasActiveRoute()) {
    latitude_ = route_.pointAt(0)->latitude;
    longitude_ = route_.pointAt(0)->longitude;
  }
  lastFixAtMs_ = nowMs;
  initialized_ = true;
  return true;
}

bool GPSSimulator::nextFix(uint32_t nowMs, GpsFix& fix) {
  if (!initialized_) {
    return false;
  }

  if (routeRevision_ != route_.revision()) {
    routeRevision_ = route_.revision();
    segmentIndex_ = 1;
    segmentProgressMeters_ = 0.0;
    if (route_.hasActiveRoute()) {
      latitude_ = route_.pointAt(0)->latitude;
      longitude_ = route_.pointAt(0)->longitude;
      firstFixPending_ = true;
      finished_ = false;
    }
  }

  double speedMetersPerSecond = 0.0;
  double headingDegrees = 0.0;
  if (firstFixPending_) {
    firstFixPending_ = false;
  } else if (!route_.hasActiveRoute() || finished_) {
    if (nowMs - lastFixAtMs_ < kIdleIntervalMs) {
      return false;
    }
  } else {
    const uint32_t sinceLastFix = nowMs - lastFixAtMs_;
    while (segmentIndex_ < route_.pointCount()) {
      const navigation::RoutePoint* from = route_.pointAt(segmentIndex_ - 1);
      const navigation::RoutePoint* to = route_.pointAt(segmentIndex_);
      const double segmentLength = distanceBetween(
          from->latitude, from->longitude, to->latitude, to->longitude);
      if (segmentLength <= kMinimumSegmentMeters) {
        latitude_ = to->latitude;
        longitude_ = to->longitude;
        ++segmentIndex_;
        segmentProgressMeters_ = 0.0;
        continue;
      }

      const double distance = std::min(
          stepMeters_, segmentLength - segmentProgressMeters_);
      const uint32_t waitMs = std::max(kMinimumFixIntervalMs,
          static_cast<uint32_t>(std::ceil(distance * intervalMs_ / stepMeters_)));
      if (sinceLastFix < waitMs) {
        return false;
      }
      const double bearing = initialBearing(
          from->latitude, from->longitude, to->latitude, to->longitude);
      segmentProgressMeters_ += distance;
      if (segmentProgressMeters_ >= segmentLength) {
        latitude_ = to->latitude;
        longitude_ = to->longitude;
        ++segmentIndex_;
        segmentProgressMeters_ = 0.0;
      } else {
        coordinateAtDistance(from->latitude, from->longitude, bearing,
                             segmentProgressMeters_, latitude_, longitude_);
      }
      speedMetersPerSecond = distance * 1000.0 / sinceLastFix;
      headingDegrees = bearing * kRadiansToDegrees;
      if (headingDegrees < 0.0) {
        headingDegrees += 360.0;
      }
      break;
    }
    finished_ = segmentIndex_ >= route_.pointCount();
  }

  fix.latitude = latitude_;
  fix.longitude = longitude_;
  fix.accuracyMeters = accuracyMeters_;
  fix.speedMetersPerSecond = speedMetersPerSecond;
  fix.headingDegrees = headingDegrees;
  fix.source = GpsFixSource::Simulation;

  lastFixAtMs_ = nowMs;
  return true;
}

bool GPSSimulator::isFinished() const {
  return finished_;
}

}
}
