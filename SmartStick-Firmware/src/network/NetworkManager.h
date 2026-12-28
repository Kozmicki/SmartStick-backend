#ifndef SMARTSTICK_NETWORK_MANAGER_H
#define SMARTSTICK_NETWORK_MANAGER_H

#include <stdint.h>

#include "BluetoothPanManager.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "freertos/FreeRTOS.h"
#include "freertos/portmacro.h"

namespace smartstick {
namespace network {

class NetworkManager {
 public:
  NetworkManager();

  bool begin(const char* deviceName);
  void loop();
  bool isConnected() const;

 private:
  static void wifiEventHandler(void* argument, esp_event_base_t eventBase,
                               int32_t eventId, void* eventData);
  void handleWifiEvent(esp_event_base_t eventBase, int32_t eventId,
                       void* eventData);
  bool startNextProfile(uint64_t nowMs);
  bool hasWifiProfile() const;

  bool started_;
  bool hasConfiguredProfile_;
  bool connecting_;
  bool wifiConnected_;
  bool wifiGotIpEvent_;
  bool wifiDisconnectedEvent_;
  bool wasPanConnected_;
  mutable portMUX_TYPE eventMux_;
  esp_netif_t* wifiNetif_;
  BluetoothPanManager bluetoothPanManager_;
  unsigned int nextProfileIndex_;
  uint64_t attemptStartedAtMs_;
  uint64_t retryAtMs_;
};

}
}

#endif
