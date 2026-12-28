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

RouteManager::RouteManager()
    : sessionId_(), points_(), pointCount_(0), pageOffset_(0), totalPoints_(0),
      revision_(0) {}

bool RouteManager::setActiveRoute(const char* sessionId, const RoutePoint* points,
                                  size_t pointCount) {
  return setRoutePage(sessionId, points, pointCount, 0, pointCount);
}

bool RouteManager::setRoutePage(const char* sessionId, const RoutePoint* points,
                                size_t pointCount, size_t offset, size_t totalPoints) {
  if (!validObjectId(sessionId) || points == nullptr || pointCount < 2 ||
      pointCount > kMaxRoutePoints || totalPoints < 2 || totalPoints > 25000 ||
      offset >= totalPoints - 1 ||
      pointCount != (totalPoints - offset < kMaxRoutePoints
          ? totalPoints - offset : static_cast<size_t>(kMaxRoutePoints))) {
    return false;
  }
  for (size_t index = 0; index < pointCount; ++index) {
    if (!validPoint(points[index])) {
      return false;
    }
  }

  const bool sameSession = hasActiveRoute() && std::strcmp(sessionId, sessionId_) == 0;
  if ((!sameSession && offset != 0) ||
      (sameSession && totalPoints != totalPoints_)) return false;

  bool unchanged = sameSession && offset == pageOffset_ && pointCount == pointCount_;
  for (size_t index = 0; unchanged && index < pointCount; ++index) {
    unchanged = points_[index].latitude == points[index].latitude &&
        points_[index].longitude == points[index].longitude;
  }
  if (unchanged) {
    return true;
  }
  if (sameSession &&
      (!hasNextPage() || offset != pageOffset_ + pointCount_ - 1 ||
       points[0].latitude != points_[pointCount_ - 1].latitude ||
       points[0].longitude != points_[pointCount_ - 1].longitude)) return false;

  clear();
  std::memcpy(points_, points, pointCount * sizeof(RoutePoint));
  std::memcpy(sessionId_, sessionId, 24);
  sessionId_[24] = '\0';
  pointCount_ = pointCount;
  pageOffset_ = offset;
  totalPoints_ = totalPoints;
  ++revision_;
  return true;
}

void RouteManager::clear() {
  const bool hadRoute = pointCount_ != 0;
  for (size_t index = 0; index < pointCount_; ++index) {
    points_[index] = {0.0, 0.0};
  }
  sessionId_[0] = '\0';
  pointCount_ = 0;
  pageOffset_ = 0;
  totalPoints_ = 0;
  if (hadRoute) {
    ++revision_;
  }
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

size_t RouteManager::pageOffset() const {
  return pageOffset_;
}

size_t RouteManager::totalPoints() const {
  return totalPoints_;
}

bool RouteManager::hasNextPage() const {
  return hasActiveRoute() && pageOffset_ + pointCount_ < totalPoints_;
}

const RoutePoint* RouteManager::pointAt(size_t index) const {
  return index < pointCount_ ? &points_[index] : nullptr;
}

uint32_t RouteManager::revision() const {
  return revision_;
}

}
}
