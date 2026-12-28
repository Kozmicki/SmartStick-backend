#include "RouteManager.h"

#include <cmath>
#include <cstring>

namespace {

bool validObjectId(const char* value) {
  if (value == nullptr || std::strlen(value) != 24) {
    return false;
  }
  for (size_t index = 0; index < 24; ++index) {
    const char digit = value[index];
    if (!((digit >= '0' && digit <= '9') ||
          (digit >= 'a' && digit <= 'f') ||
          (digit >= 'A' && digit <= 'F'))) {
      return false;
    }
  }
  return true;
}

bool validPoint(const smartstick::navigation::RoutePoint& point) {
  return std::isfinite(point.latitude) && point.latitude >= -90.0 &&
      point.latitude <= 90.0 && std::isfinite(point.longitude) &&
      point.longitude >= -180.0 && point.longitude <= 180.0;
}

}

namespace smartstick {
namespace navigation {

RouteManager::RouteManager() : sessionId_(), points_(), pointCount_(0) {}

bool RouteManager::setActiveRoute(const char* sessionId, const RoutePoint* points,
                                  size_t pointCount) {
  if (!validObjectId(sessionId) || points == nullptr || pointCount < 2 ||
      pointCount > kMaxRoutePoints) {
    return false;
  }
  for (size_t index = 0; index < pointCount; ++index) {
    if (!validPoint(points[index])) {
      return false;
    }
  }

  clear();
  std::memcpy(points_, points, pointCount * sizeof(RoutePoint));
  std::memcpy(sessionId_, sessionId, 24);
  sessionId_[24] = '\0';
  pointCount_ = pointCount;
  return true;
}

void RouteManager::clear() {
  for (size_t index = 0; index < pointCount_; ++index) {
    points_[index] = {0.0, 0.0};
  }
  sessionId_[0] = '\0';
  pointCount_ = 0;
}

bool RouteManager::hasActiveRoute() const {
  return pointCount_ >= 2 && sessionId_[0] != '\0';
}

const char* RouteManager::sessionId() const {
  return sessionId_;
}

size_t RouteManager::pointCount() const {
  return pointCount_;
}

const RoutePoint* RouteManager::pointAt(size_t index) const {
  return index < pointCount_ ? &points_[index] : nullptr;
}

}
}
