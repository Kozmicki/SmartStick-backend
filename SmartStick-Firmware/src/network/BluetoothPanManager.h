#ifndef SMARTSTICK_BLUETOOTH_PAN_MANAGER_H
#define SMARTSTICK_BLUETOOTH_PAN_MANAGER_H

#include <stdint.h>

#include "esp_bt_defs.h"
#include "esp_gap_bt_api.h"
#include "esp_pan_api.h"
#include "freertos/FreeRTOS.h"
#include "freertos/portmacro.h"

namespace smartstick {
namespace network {

class BluetoothPanManager {
 public:
  BluetoothPanManager();

  bool begin(const char* localName, const char* targetName);
  void loop();
  bool isConnected() const;

 private:
  static void gapCallback(esp_bt_gap_cb_event_t event,
                          esp_bt_gap_cb_param_t* parameter);
  static void panCallback(esp_pan_cb_event_t event,
                          esp_pan_cb_param_t* parameter);
  void processGapEvent(esp_bt_gap_cb_event_t event,
                       esp_bt_gap_cb_param_t* parameter);
  void processPanEvent(esp_pan_cb_event_t event,
                       esp_pan_cb_param_t* parameter);
  bool startDiscovery();

  static BluetoothPanManager* instance_;
  mutable portMUX_TYPE stateMux_;
  char localName_[32];
  char targetName_[ESP_BT_GAP_MAX_BDNAME_LEN + 1];
  esp_bd_addr_t peerAddress_;
  uint16_t pendingHandle_;
  bool started_;
  bool panInitialized_;
  bool discoveryPending_;
  bool discoveryStopped_;
  bool peerFound_;
  bool connectionOpened_;
  bool connectionClosed_;
  bool connectionPending_;
  bool connected_;
  uint64_t retryAtMs_;
};

}
}

#endif
