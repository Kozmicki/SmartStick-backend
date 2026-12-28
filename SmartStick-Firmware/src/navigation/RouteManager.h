#ifndef SMARTSTICK_ROUTE_MANAGER_H
#define SMARTSTICK_ROUTE_MANAGER_H

#include <stddef.h>
#include <stdint.h>

namespace smartstick {
namespace navigation {

struct RoutePoint {
  double latitude;
  double longitude;
};

class RouteManager {
 public:
  enum { kMaxRoutePoints = 512 };

  RouteManager();

  bool setActiveRoute(const char* sessionId, const RoutePoint* points, size_t pointCount);
  bool setRoutePage(const char* sessionId, const RoutePoint* points, size_t pointCount,
                    size_t offset, size_t totalPoints);
  void clear();
  bool hasActiveRoute() const;
  const char* sessionId() const;
  size_t pointCount() const;
  size_t pageOffset() const;
  size_t totalPoints() const;
  bool hasNextPage() const;
  const RoutePoint* pointAt(size_t index) const;
  uint32_t revision() const;

 private:
  char sessionId_[25];
  RoutePoint points_[kMaxRoutePoints];
  size_t pointCount_;
  size_t pageOffset_;
  size_t totalPoints_;
  uint32_t revision_;
};

}
}

#endif
