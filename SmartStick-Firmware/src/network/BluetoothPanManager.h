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

  bool begin(const char* localName);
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

  static BluetoothPanManager* instance_;
  mutable portMUX_TYPE stateMux_;
  char localName_[32];
  char targetName_[ESP_BT_GAP_MAX_BDNAME_LEN + 1];
  esp_bd_addr_t peerAddress_;
  esp_bd_addr_t activePeerAddress_;
  esp_bd_addr_t openedPeerAddress_;
  uint16_t pendingHandle_;
  uint16_t activeHandle_;
  uint16_t closedHandle_;
  esp_pan_status_t openedStatus_;
  bool started_;
  bool panInitialized_;
  bool panReady_;
  bool peerAddressValid_;
  bool peerAddressNeedsSave_;
  bool discoveryActive_;
  bool discoveryCancelRequested_;
  bool connectionOpened_;
  bool connectionClosed_;
  bool connectionPending_;
  bool disconnectPending_;
  bool connected_;
  uint64_t retryAtMs_;
};

}
}

#endif
