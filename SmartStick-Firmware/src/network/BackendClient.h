#ifndef SMARTSTICK_BACKEND_CLIENT_H
#define SMARTSTICK_BACKEND_CLIENT_H

#include "network/NetworkManager.h"

namespace smartstick {
namespace network {

class BackendClient {
 public:
  explicit BackendClient(const NetworkManager& networkManager);

  bool begin();
  bool checkConnection();

 private:
  const NetworkManager& networkManager_;
  bool configured_;
};

}
}

#endif
