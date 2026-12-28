#include "gps/GPSSimulator.h"

#include <cassert>
#include <cmath>
#include <iostream>

int main() {
  using smartstick::gps::GPSSimulator;
  using smartstick::gps::GpsFix;
  using smartstick::gps::GpsFixSource;

  GPSSimulator simulator(43.0487369, 17.434525, 43.0535958, 17.4354867, 15.0, 1000, 5.0);
  assert(simulator.begin(10000));

  GpsFix fix = {};
  assert(simulator.nextFix(10000, fix));
  assert(std::fabs(fix.latitude - 43.0487369) < 0.000001);
  assert(std::fabs(fix.longitude - 17.434525) < 0.000001);
  assert(fix.speedMetersPerSecond == 0.0);
  assert(fix.source == GpsFixSource::Simulation);
  assert(!simulator.nextFix(10999, fix));

  assert(simulator.nextFix(11000, fix));
  assert(fix.latitude > 43.0487369);
  assert(fix.longitude > 17.434525);
  assert(std::fabs(fix.speedMetersPerSecond - 15.0) < 0.01);
  assert(fix.accuracyMeters == 5.0);

  uint32_t nowMs = 12000;
  unsigned int generatedFixes = 2;
  while (!simulator.isFinished() && generatedFixes < 100) {
    assert(simulator.nextFix(nowMs, fix));
    nowMs += 1000;
    ++generatedFixes;
  }

  assert(simulator.isFinished());
  assert(std::fabs(fix.latitude - 43.0535958) < 0.000001);
  assert(std::fabs(fix.longitude - 17.4354867) < 0.000001);
  assert(!simulator.nextFix(nowMs, fix));

  GPSSimulator invalid(91.0, 17.0, 43.0, 17.1, 15.0, 1000, 5.0);
  assert(!invalid.begin(0));
  GPSSimulator zeroInterval(43.0, 17.0, 43.1, 17.1, 15.0, 0, 5.0);
  assert(!zeroInterval.begin(0));

  std::cout << "Svi testovi GPS simulacije su prošli.\n";
  return 0;
}
