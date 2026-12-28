#include "GPSSimulator.h"

#include <algorithm>
#include <cmath>

namespace {

const double kEarthRadiusMeters = 6371000.0;
const double kDegreesToRadians = 0.017453292519943295;
const double kRadiansToDegrees = 57.29577951308232;
const double kPi = 3.14159265358979323846;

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

GPSSimulator::GPSSimulator(double startLatitude, double startLongitude,
                           double endLatitude, double endLongitude,
                           double stepMeters, uint32_t intervalMs,
                           double accuracyMeters)
    : startLatitude_(startLatitude),
      startLongitude_(startLongitude),
      endLatitude_(endLatitude),
      endLongitude_(endLongitude),
      stepMeters_(stepMeters),
      intervalMs_(intervalMs),
      accuracyMeters_(accuracyMeters),
      distanceMeters_(0.0),
      initialBearingRadians_(0.0),
      progressMeters_(0.0),
      lastProgressMeters_(0.0),
      startedAtMs_(0),
      lastFixAtMs_(0),
      initialized_(false),
      firstFixPending_(true),
      finished_(false) {}

bool GPSSimulator::begin(uint32_t nowMs) {
  initialized_ = false;
  finished_ = false;
  firstFixPending_ = true;
  progressMeters_ = 0.0;
  lastProgressMeters_ = 0.0;

  if (!validCoordinate(startLatitude_, startLongitude_) ||
      !validCoordinate(endLatitude_, endLongitude_) ||
      !std::isfinite(stepMeters_) || stepMeters_ <= 0.0 ||
      intervalMs_ == 0 ||
      !std::isfinite(accuracyMeters_) || accuracyMeters_ < 0.0) {
    return false;
  }

  distanceMeters_ = distanceBetween(
      startLatitude_, startLongitude_, endLatitude_, endLongitude_);
  if (!std::isfinite(distanceMeters_) || distanceMeters_ <= 0.001) {
    return false;
  }

  initialBearingRadians_ = initialBearing(
      startLatitude_, startLongitude_, endLatitude_, endLongitude_);
  startedAtMs_ = nowMs;
  lastFixAtMs_ = nowMs;
  initialized_ = true;
  return true;
}

bool GPSSimulator::nextFix(uint32_t nowMs, GpsFix& fix) {
  if (!initialized_ || finished_) {
    return false;
  }

  const bool firstFix = firstFixPending_;
  double speedMetersPerSecond = 0.0;
  if (firstFix) {
    progressMeters_ = 0.0;
    firstFixPending_ = false;
  } else {
    const uint32_t sinceLastFix = nowMs - lastFixAtMs_;
    if (sinceLastFix < intervalMs_) {
      return false;
    }

    const uint32_t elapsedIntervals = (nowMs - startedAtMs_) / intervalMs_;
    progressMeters_ = std::min(
        distanceMeters_, static_cast<double>(elapsedIntervals) * stepMeters_);
    speedMetersPerSecond = sinceLastFix == 0
        ? 0.0
        : (progressMeters_ - lastProgressMeters_) * 1000.0 / sinceLastFix;
  }

  coordinateAtDistance(
      startLatitude_, startLongitude_, initialBearingRadians_, progressMeters_,
      fix.latitude, fix.longitude);
  fix.accuracyMeters = accuracyMeters_;
  fix.speedMetersPerSecond = speedMetersPerSecond;
  fix.headingDegrees = initialBearingRadians_ * kRadiansToDegrees;
  if (fix.headingDegrees < 0.0) {
    fix.headingDegrees += 360.0;
  }
  fix.source = GpsFixSource::Simulation;

  lastFixAtMs_ = nowMs;
  lastProgressMeters_ = progressMeters_;
  if (progressMeters_ >= distanceMeters_) {
    finished_ = true;
  }
  return true;
}

bool GPSSimulator::isFinished() const {
  return finished_;
}

}
}
