#include "GpsFilter.h"

#include <cmath>

namespace {

bool validSource(smartstick::gps::GpsFixSource source) {
  return source == smartstick::gps::GpsFixSource::Device ||
      source == smartstick::gps::GpsFixSource::Simulation;
}

bool validFix(const smartstick::gps::GpsFix& fix, double maximumAccuracyMeters) {
  return validSource(fix.source) &&
      std::isfinite(fix.latitude) && fix.latitude >= -90.0 && fix.latitude <= 90.0 &&
      std::isfinite(fix.longitude) && fix.longitude >= -180.0 && fix.longitude <= 180.0 &&
      std::isfinite(fix.accuracyMeters) && fix.accuracyMeters >= 0.0 &&
      fix.accuracyMeters <= maximumAccuracyMeters &&
      std::isfinite(fix.speedMetersPerSecond) && fix.speedMetersPerSecond >= 0.0 &&
      fix.speedMetersPerSecond <= 100.0 &&
      std::isfinite(fix.headingDegrees) && fix.headingDegrees >= 0.0 &&
      fix.headingDegrees <= 360.0;
}

double normalizeHeading(double heading) {
  heading = std::fmod(heading, 360.0);
  return heading < 0.0 ? heading + 360.0 : heading;
}

double normalizeLongitude(double longitude) {
  if (longitude > 180.0) return longitude - 360.0;
  if (longitude < -180.0) return longitude + 360.0;
  return longitude;
}

}

namespace smartstick {
namespace gps {

GpsFilter::GpsFilter(double smoothingFactor, double maximumAccuracyMeters)
    : smoothingFactor_(smoothingFactor),
      maximumAccuracyMeters_(maximumAccuracyMeters),
      lastFilteredFix_(),
      configured_(std::isfinite(smoothingFactor) && smoothingFactor > 0.0 &&
          smoothingFactor <= 1.0 && std::isfinite(maximumAccuracyMeters) &&
          maximumAccuracyMeters >= 0.0),
      hasFilteredFix_(false) {}

bool GpsFilter::update(const GpsFix& input, GpsFix& output) {
  if (!configured_ || !validFix(input, maximumAccuracyMeters_)) {
    reset();
    return false;
  }

  if (!hasFilteredFix_ || input.source != lastFilteredFix_.source) {
    output = input;
    lastFilteredFix_ = output;
    hasFilteredFix_ = true;
    return true;
  }

  output = lastFilteredFix_;
  output.latitude += smoothingFactor_ * (input.latitude - output.latitude);
  const double longitudeDifference = std::fmod(
      input.longitude - output.longitude + 540.0, 360.0) - 180.0;
  output.longitude = normalizeLongitude(
      output.longitude + smoothingFactor_ * longitudeDifference);
  output.accuracyMeters = input.accuracyMeters;
  output.speedMetersPerSecond +=
      smoothingFactor_ * (input.speedMetersPerSecond - output.speedMetersPerSecond);

  double headingDifference = std::fmod(
      input.headingDegrees - output.headingDegrees + 540.0, 360.0) - 180.0;
  output.headingDegrees = normalizeHeading(
      output.headingDegrees + smoothingFactor_ * headingDifference);
  output.source = input.source;

  lastFilteredFix_ = output;
  return true;
}

void GpsFilter::reset() {
  lastFilteredFix_ = {};
  hasFilteredFix_ = false;
}

}
}
