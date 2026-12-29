#include "network/DeviceConfiguration.h"
#include "telemetry/SensorSchedule.h"

#include <cassert>
#include <cstring>
#include <iostream>

int main() {
  using smartstick::network::parseSensorInterval;
  using smartstick::telemetry::SensorSchedule;

  uint32_t interval = 60000;
  const auto parse = [&](const char* json) {
    return parseSensorInterval(json, std::strlen(json), interval);
  };
  assert(parse("{\"configuration\":{\"telemetryIntervalSeconds\":15,\"gpsIntervalSeconds\":15,\"sensorIntervalSeconds\":15}}"));
  assert(interval == 15000);
  assert(parse("{\"configuration\":{\"telemetryIntervalSeconds\":90,\"gpsIntervalSeconds\":3600,\"sensorIntervalSeconds\":3600}}"));
  assert(interval == 3600000);
  assert(!parse("{\"configuration\":{\"telemetryIntervalSeconds\":14,\"gpsIntervalSeconds\":30,\"sensorIntervalSeconds\":60}}"));
  assert(!parse("{\"configuration\":{\"telemetryIntervalSeconds\":91,\"gpsIntervalSeconds\":120,\"sensorIntervalSeconds\":120}}"));
  assert(!parse("{\"configuration\":{\"telemetryIntervalSeconds\":15,\"gpsIntervalSeconds\":15,\"sensorIntervalSeconds\":14}}"));
  assert(!parse("{\"configuration\":{\"telemetryIntervalSeconds\":30,\"gpsIntervalSeconds\":30,\"sensorIntervalSeconds\":29}}"));
  assert(!parse("{\"configuration\":{\"telemetryIntervalSeconds\":30,\"gpsIntervalSeconds\":29,\"sensorIntervalSeconds\":60}}"));
  assert(!parse("{\"configuration\":{\"telemetryIntervalSeconds\":30,\"gpsIntervalSeconds\":30,\"sensorIntervalSeconds\":3601}}"));
  assert(!parse("{\"configuration\":{\"telemetryIntervalSeconds\":30,\"gpsIntervalSeconds\":30,\"sensorIntervalSeconds\":15.5}}"));
  assert(!parse("{\"configuration\":{\"telemetryIntervalSeconds\":30,\"gpsIntervalSeconds\":30}}"));
  assert(!parse("{\"configuration\":{\"telemetryIntervalSeconds\":30,\"gpsIntervalSeconds\":30,\"sensorIntervalSeconds\":\"60\"}}"));
  assert(!parse("{\"configuration\":null}"));
  assert(!parse("{}"));
  assert(!parse("{} trailing"));
  assert(!parse("invalid"));
  assert(interval == 3600000);

  SensorSchedule schedule(60000);
  assert(schedule.due(100));
  schedule.recordAttempt(100);
  assert(!schedule.due(60099));
  assert(schedule.due(60100));
  schedule.setIntervalMs(15000);
  assert(!schedule.due(15099));
  assert(schedule.due(15100));
  schedule.setIntervalMs(3600000);
  assert(!schedule.due(3600099));
  assert(schedule.due(3600100));
  schedule.reset();
  assert(schedule.due(200));
  schedule.setIntervalMs(15000);
  schedule.recordAttempt(UINT32_MAX - 10000U);
  assert(!schedule.due(4998));
  assert(schedule.due(4999));

  std::cout << "Host test konfiguracije senzora je prošao.\n";
}
