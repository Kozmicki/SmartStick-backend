#include "telemetry/LatestLocation.h"
#include "gps/GPSSimulator.h"

#include <cassert>
#include <iostream>

namespace {

struct FakeSender {
  bool connected = true;
  int attempts = 0;
  smartstick::gps::GpsFix received = {};

  bool sendLocation(const smartstick::gps::GpsFix& fix) {
    ++attempts;
    if (!connected) return false;
    received = fix;
    return true;
  }
};

smartstick::gps::GpsFix fixAt(double latitude) {
  return {latitude, 17.0, 5.0, 1.0, 0.0, smartstick::gps::GpsFixSource::Simulation};
}

}

int main() {
  using smartstick::telemetry::LatestLocation;
  using smartstick::telemetry::SendResult;
  LatestLocation location;
  FakeSender sender;
  smartstick::gps::GpsFix sent = {};

  assert(location.send(true, sender, sent) == SendResult::NothingToSend);
  location.update(fixAt(43.0));
  assert(location.send(true, sender, sent) == SendResult::Sent);
  assert(sent.latitude == 43.0);
  assert(location.send(true, sender, sent) == SendResult::NothingToSend);

  for (int step = 1; step <= 900; ++step) {
    location.update(fixAt(43.0 + step * 0.000001));
    assert(location.send(false, sender, sent) == SendResult::NothingToSend);
  }
  assert(sender.attempts == 1);
  sender.connected = false;
  assert(location.send(true, sender, sent) == SendResult::Failed);
  location.update(fixAt(43.001));
  sender.connected = true;
  assert(location.send(true, sender, sent) == SendResult::Sent);
  assert(sender.received.latitude == 43.001);
  assert(location.send(true, sender, sent) == SendResult::NothingToSend);

  smartstick::navigation::RouteManager route;
  const smartstick::navigation::RoutePoint points[] = {{43.0, 17.0}, {43.2, 17.0}};
  assert(route.setActiveRoute("0123456789abcdef01234567", points, 2));
  smartstick::gps::GPSSimulator simulator(route, 43.0, 17.0, 15.0, 1000, 5.0);
  assert(simulator.begin(0));
  LatestLocation movingLocation;
  FakeSender movingSender;
  smartstick::gps::GpsFix movingFix = {};
  assert(simulator.nextFix(0, movingFix));
  movingLocation.update(movingFix);
  assert(movingLocation.send(true, movingSender, sent) == SendResult::Sent);
  double beforeOutage = 0.0;
  for (uint32_t seconds = 1; seconds <= 900; ++seconds) {
    assert(simulator.nextFix(seconds * 1000, movingFix));
    movingLocation.update(movingFix);
    const bool online = seconds < 200 || seconds >= 400;
    const SendResult result = movingLocation.send(online, movingSender, sent);
    assert(result == (online ? SendResult::Sent : SendResult::NothingToSend));
    if (seconds == 199) beforeOutage = sent.latitude;
    if (seconds == 400) {
      assert(sent.latitude > beforeOutage);
      assert(sent.latitude == movingFix.latitude);
    }
  }
  assert(movingSender.attempts == 701);

  std::cout << "Test najnovije lokacije i prekida veze je prošao.\n";
}
