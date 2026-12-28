#ifndef SMARTSTICK_BACKEND_CLIENT_H
#define SMARTSTICK_BACKEND_CLIENT_H

#include "gps/GpsFix.h"
#include "navigation/RouteManager.h"
#include "network/NetworkManager.h"

namespace smartstick {
namespace network {

class BackendClient {
 public:
  explicit BackendClient(const NetworkManager& networkManager);

  bool begin();
  bool checkConnection();
  bool fetchActiveRoute(navigation::RouteManager& routeManager);
  bool sendLocation(const gps::GpsFix& fix);

 private:
  const NetworkManager& networkManager_;
  bool configured_;
};

}
}

#endif
