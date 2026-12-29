#ifndef SMARTSTICK_BACKEND_CLIENT_H
#define SMARTSTICK_BACKEND_CLIENT_H

#include <stddef.h>
#include <stdint.h>

#include "gps/GpsFix.h"
#include "navigation/RouteManager.h"
#include "network/NetworkManager.h"
#include "telemetry/SosQueue.h"

namespace smartstick {
namespace network {

class BackendClient {
 public:
  explicit BackendClient(const NetworkManager& networkManager);

  bool begin();
  bool checkConnection(char* assignedPersonId, char* assignmentId);
  bool fetchSensorInterval(uint32_t& intervalMs);
  bool fetchActiveRoute(navigation::RouteManager& routeManager, bool nextPage = false);
  bool sendLocation(const gps::GpsFix& fix);
  telemetry::SosDelivery sendSos(const char* eventId, const char* personId, const char* assignmentId);
  bool sendSimulatedSensors(bool gpsSimulationStarted);
  bool sendVoiceCommand(const uint8_t* audio, size_t audioLength);

 private:
  const NetworkManager& networkManager_;
  bool configured_;
};

}
}

#endif
