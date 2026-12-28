#include "gps/GPSSimulator.h"
#include "navigation/RouteManager.h"

#include <cassert>
#include <cmath>
#include <iostream>

int main() {
  using smartstick::gps::GPSSimulator;
  using smartstick::gps::GpsFix;
  using smartstick::gps::GpsFixSource;
  using smartstick::navigation::RouteManager;
  using smartstick::navigation::RoutePoint;

  RouteManager route;
  GPSSimulator simulator(route, 43.0487369, 17.434525, 15.0, 1000, 5.0);
  assert(simulator.begin(10000));
  GpsFix fix = {};
  assert(simulator.nextFix(10000, fix));
  assert(std::fabs(fix.latitude - 43.0487369) < 0.000001);
  assert(std::fabs(fix.longitude - 17.434525) < 0.000001);
  assert(fix.source == GpsFixSource::Simulation);
  assert(!simulator.nextFix(39999, fix));
  assert(simulator.nextFix(40000, fix));
  assert(fix.speedMetersPerSecond == 0.0);

  const char session[] = "0123456789abcdef01234567";
  const RoutePoint corners[] = {
      {43.0, 17.0}, {43.00009, 17.0}, {43.00009, 17.0},
      {43.00009, 17.00012}};
  assert(route.setActiveRoute(session, corners, 4));
  assert(simulator.nextFix(40100, fix));
  assert(std::fabs(fix.latitude - corners[0].latitude) < 0.000001);
  assert(std::fabs(fix.longitude - corners[0].longitude) < 0.000001);
  assert(!simulator.nextFix(40199, fix));
  assert(simulator.nextFix(41100, fix));
  assert(std::fabs(fix.latitude - corners[1].latitude) < 0.000001);
  assert(std::fabs(fix.longitude - corners[1].longitude) < 0.000001);
  assert(!simulator.isFinished());

  const uint32_t revision = route.revision();
  assert(route.setActiveRoute(session, corners, 4));
  assert(route.revision() == revision);
  assert(simulator.nextFix(42100, fix));
  assert(std::fabs(fix.latitude - corners[3].latitude) < 0.000001);
  assert(std::fabs(fix.longitude - corners[3].longitude) < 0.000001);
  assert(simulator.isFinished());
  assert(!simulator.nextFix(72099, fix));
  assert(simulator.nextFix(72100, fix));
  assert(fix.speedMetersPerSecond == 0.0);
  assert(std::fabs(fix.longitude - corners[3].longitude) < 0.000001);

  route.clear();
  assert(!simulator.nextFix(72101, fix));
  assert(simulator.nextFix(102100, fix));
  assert(std::fabs(fix.longitude - corners[3].longitude) < 0.000001);

  const RoutePoint next[] = {{43.1, 17.1}, {43.1003, 17.1}};
  assert(route.setActiveRoute("fedcba9876543210fedcba98", next, 2));
  assert(simulator.nextFix(102200, fix));
  assert(!simulator.isFinished());
  assert(std::fabs(fix.latitude - next[0].latitude) < 0.000001);
  assert(simulator.nextFix(103200, fix));
  assert(fix.latitude > next[0].latitude && fix.latitude < next[1].latitude);
  assert(std::fabs(fix.speedMetersPerSecond - 15.0) < 0.01);

  RouteManager pagedRoute;
  RoutePoint fullRoute[513];
  for (size_t index = 0; index < 513; ++index) {
    fullRoute[index] = {43.0 + index * 0.00001, 17.0 + (index % 2) * 0.00001};
  }
  assert(!pagedRoute.setRoutePage(session, fullRoute + 511, 2, 511, 513));
  assert(pagedRoute.setRoutePage(session, fullRoute, 512, 0, 512));
  assert(!pagedRoute.hasNextPage());
  pagedRoute.clear();
  assert(pagedRoute.setRoutePage(session, fullRoute, 512, 0, 513));
  assert(pagedRoute.hasNextPage());
  GPSSimulator pagedSimulator(pagedRoute, 43.0, 17.0, 1000.0, 1000, 5.0);
  assert(pagedSimulator.begin(0));
  assert(pagedSimulator.nextFix(0, fix));
  for (uint32_t index = 1; index < 512; ++index) {
    assert(pagedSimulator.nextFix(index * 1000, fix));
    assert(fix.latitude == fullRoute[index].latitude);
    assert(fix.longitude == fullRoute[index].longitude);
  }
  assert(pagedSimulator.isFinished() && pagedRoute.hasNextPage());
  const uint32_t pageRevision = pagedRoute.revision();
  assert(pagedRoute.setRoutePage(session, fullRoute, 512, 0, 513));
  assert(pagedRoute.revision() == pageRevision);
  assert(!pagedSimulator.nextFix(511001, fix));
  RoutePoint disconnected[] = {fullRoute[511], fullRoute[512]};
  disconnected[0].latitude += 0.001;
  assert(!pagedRoute.setRoutePage(session, disconnected, 2, 511, 513));
  assert(!pagedRoute.setRoutePage(session, fullRoute + 511, 2, 511, 514));
  assert(pagedRoute.setRoutePage(session, fullRoute + 511, 2, 511, 513));
  assert(!pagedRoute.hasNextPage() && pagedRoute.pageOffset() == 511);
  assert(pagedSimulator.nextFix(512000, fix));
  assert(fix.latitude == fullRoute[511].latitude);
  assert(!pagedSimulator.isFinished());
  assert(pagedSimulator.nextFix(513000, fix));
  assert(fix.latitude == fullRoute[512].latitude);
  assert(fix.longitude == fullRoute[512].longitude);
  assert(pagedSimulator.isFinished());

  GPSSimulator invalid(route, 91.0, 17.0, 15.0, 1000, 5.0);
  assert(!invalid.begin(0));
  GPSSimulator zeroInterval(route, 43.0, 17.0, 15.0, 0, 5.0);
  assert(!zeroInterval.begin(0));

  std::cout << "Svi testovi GPS simulacije su prošli.\n";
  return 0;
}
