#include "gps/GpsFilter.h"
#include "motors/VibrationManager.h"
#include "navigation/DeviationDetector.h"
#include "navigation/NavigationState.h"
#include "navigation/RouteConfirmation.h"
#include "navigation/RouteManager.h"

#include <cassert>
#include <cmath>
#include <cstring>
#include <iostream>

namespace {

smartstick::gps::GpsFix makeFix(double latitude, double longitude, double accuracy,
                                double speed = 0.0, double heading = 0.0) {
  smartstick::gps::GpsFix fix = {};
  fix.latitude = latitude;
  fix.longitude = longitude;
  fix.accuracyMeters = accuracy;
  fix.speedMetersPerSecond = speed;
  fix.headingDegrees = heading;
  fix.source = smartstick::gps::GpsFixSource::Simulation;
  return fix;
}

class FakeMotorOutput : public smartstick::motors::MotorOutput {
 public:
  bool begin() override { return true; }
  bool write(uint8_t leftDuty, uint8_t rightDuty) override {
    left = leftDuty;
    right = rightDuty;
    return true;
  }
  uint8_t left = 0;
  uint8_t right = 0;
};

}

int main() {
  using smartstick::gps::GpsFilter;
  using smartstick::gps::GpsFix;
  using smartstick::navigation::DeviationDetector;
  using smartstick::navigation::DeviationResult;
  using smartstick::navigation::DeviationSide;
  using smartstick::navigation::NavigationState;
  using smartstick::navigation::RouteManager;
  using smartstick::navigation::RoutePoint;
  using smartstick::navigation::RouteConfirmation;
  using smartstick::navigation::RouteConfirmationChange;

  RouteConfirmation confirmation;
  assert(confirmation.update(false, false) == RouteConfirmationChange::None);
  confirmation.routeChecked(true);
  assert(confirmation.update(true, true) == RouteConfirmationChange::None);
  confirmation.routeChecked(false);
  assert(confirmation.update(true, true) == RouteConfirmationChange::Unconfirmed);
  assert(confirmation.update(true, true) == RouteConfirmationChange::None);
  confirmation.routeChecked(true);
  assert(confirmation.update(true, true) == RouteConfirmationChange::Confirmed);
  assert(confirmation.update(true, false) == RouteConfirmationChange::Unconfirmed);
  assert(confirmation.update(true, true) == RouteConfirmationChange::None);
  confirmation.routeChecked(true);
  assert(confirmation.update(true, true) == RouteConfirmationChange::Confirmed);
  confirmation.routeChecked(false);
  assert(confirmation.update(true, true) == RouteConfirmationChange::Unconfirmed);
  assert(confirmation.update(false, true) == RouteConfirmationChange::None);

  RouteManager routeManager;
  const RoutePoint northboundRoute[] = {
    {43.0, 17.0},
    {43.001, 17.0}
  };
  const char sessionId[] = "0123456789abcdef01234567";
  assert(routeManager.setActiveRoute(sessionId, northboundRoute, 2));
  assert(routeManager.hasActiveRoute());
  assert(routeManager.pointCount() == 2);
  assert(routeManager.pointAt(2) == nullptr);
  assert(std::strcmp(routeManager.sessionId(), sessionId) == 0);

  const RoutePoint invalidPoint[] = {
    {43.0, 17.0},
    {NAN, 17.0}
  };
  assert(!routeManager.setActiveRoute(sessionId, invalidPoint, 2));
  assert(std::strcmp(routeManager.sessionId(), sessionId) == 0);
  assert(!routeManager.setActiveRoute("bad-id", northboundRoute, 2));

  RoutePoint tooManyPoints[RouteManager::kMaxRoutePoints + 1];
  for (size_t index = 0; index < RouteManager::kMaxRoutePoints + 1; ++index) {
    tooManyPoints[index] = {43.0 + index * 0.000001, 17.0};
  }
  assert(!routeManager.setActiveRoute(
      sessionId, tooManyPoints, RouteManager::kMaxRoutePoints + 1));

  DeviationDetector detector(5.0);
  DeviationResult result = {};
  const GpsFix leftOfRoute = makeFix(43.0005, 16.9998, 3.0);
  assert(detector.evaluate(leftOfRoute, routeManager, result));
  assert(result.outsideDeadZone);
  assert(result.side == DeviationSide::Left);
  assert(result.distanceMeters > 15.0 && result.distanceMeters < 20.0);

  const GpsFix rightOfRoute = makeFix(43.0005, 17.0002, 3.0);
  assert(detector.evaluate(rightOfRoute, routeManager, result));
  assert(result.outsideDeadZone);
  assert(result.side == DeviationSide::Right);

  const GpsFix insideDeadZone = makeFix(43.0005, 16.99995, 5.0);
  assert(detector.evaluate(insideDeadZone, routeManager, result));
  assert(!result.outsideDeadZone);
  assert(result.side == DeviationSide::OnRoute);
  assert(std::fabs(result.deadZoneMeters - 5.0) < 0.001);

  const GpsFix lowQualityFix = makeFix(43.0005, 16.9998, 25.0);
  assert(detector.evaluate(lowQualityFix, routeManager, result));
  assert(!result.outsideDeadZone);
  assert(std::fabs(result.deadZoneMeters - 25.0) < 0.001);
  assert(!detector.evaluate(leftOfRoute, RouteManager(), result));

  NavigationState navigation(0.5, 100.0, 5.0);
  FakeMotorOutput motorOutput;
  smartstick::motors::VibrationManager vibration(motorOutput);
  assert(vibration.begin());
  assert(navigation.update(leftOfRoute, routeManager));
  assert(vibration.update(navigation.result().side,
                          navigation.result().outsideDeadZone, 0));
  assert(motorOutput.left > 0 && motorOutput.right == 0);
  assert(!navigation.synchronizeRoute(routeManager));
  assert(navigation.result().side == DeviationSide::Left);
  assert(!navigation.update(makeFix(43.0005, 16.9998, 101.0), routeManager));
  assert(!navigation.result().outsideDeadZone);
  assert(navigation.result().side == DeviationSide::OnRoute);
  assert(vibration.update(navigation.result().side,
                          navigation.result().outsideDeadZone, 10));
  assert(motorOutput.left == 0 && motorOutput.right == 0);
  assert(navigation.update(rightOfRoute, routeManager));
  assert(navigation.result().side == DeviationSide::Right);
  assert(vibration.update(navigation.result().side,
                          navigation.result().outsideDeadZone, 20));
  assert(motorOutput.left == 0 && motorOutput.right > 0);
  assert(routeManager.setActiveRoute("fedcba9876543210fedcba98", northboundRoute, 2));
  assert(navigation.synchronizeRoute(routeManager));
  assert(!navigation.result().outsideDeadZone);
  assert(vibration.update(navigation.result().side,
                          navigation.result().outsideDeadZone, 30));
  assert(motorOutput.left == 0 && motorOutput.right == 0);
  assert(navigation.update(leftOfRoute, routeManager));
  assert(navigation.result().side == DeviationSide::Left);
  navigation.reset();
  assert(navigation.update(rightOfRoute, routeManager));
  assert(navigation.result().side == DeviationSide::Right);
  routeManager.clear();
  assert(navigation.synchronizeRoute(routeManager));
  assert(!navigation.update(leftOfRoute, routeManager));
  assert(!navigation.result().outsideDeadZone);
  assert(routeManager.setActiveRoute(sessionId, northboundRoute, 2));
  NavigationState invalidDetector(0.5, 100.0, NAN);
  assert(!invalidDetector.update(leftOfRoute, routeManager));
  assert(!invalidDetector.result().outsideDeadZone);

  GpsFilter filter(0.5, 100.0);
  GpsFix filtered = {};
  const GpsFix firstFix = makeFix(43.0, 17.0, 5.0, 2.0, 359.0);
  const GpsFix nextFix = makeFix(43.001, 17.002, 5.0, 10.0, 1.0);
  assert(filter.update(firstFix, filtered));
  assert(filter.update(nextFix, filtered));
  assert(std::fabs(filtered.latitude - 43.0005) < 0.000001);
  assert(std::fabs(filtered.longitude - 17.001) < 0.000001);
  assert(std::fabs(filtered.speedMetersPerSecond - 6.0) < 0.001);
  assert(std::fabs(filtered.headingDegrees) < 0.001);
  assert(!filter.update(makeFix(43.0, 17.0, 101.0), filtered));
  assert(filter.update(firstFix, filtered));
  assert(std::fabs(filtered.latitude - firstFix.latitude) < 0.000001);

  filter.reset();
  assert(filter.update(nextFix, filtered));
  assert(std::fabs(filtered.latitude - nextFix.latitude) < 0.000001);

  filter.reset();
  assert(filter.update(makeFix(0.0, 179.9, 5.0), filtered));
  assert(filter.update(makeFix(0.0, -179.9, 5.0), filtered));
  assert(std::fabs(std::fabs(filtered.longitude) - 180.0) < 0.001);

  routeManager.clear();
  assert(!routeManager.hasActiveRoute());
  assert(routeManager.pointCount() == 0);

  std::cout << "Svi testovi navigacije i GPS filtra su prošli.\n";
  return 0;
}
