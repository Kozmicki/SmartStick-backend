#include "BluetoothPanManager.h"

#include <cstring>

#include "esp_bt.h"
#include "esp_bt_device.h"
#include "esp_bt_main.h"
#include "esp_gap_bt_api.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_timer.h"

#include "config.h"
#include "network/PanNetif.h"
#include "utils/Logger.h"

namespace {

constexpr uint8_t kInquiryLength = 5;
constexpr uint64_t kDiscoveryRetryDelayMs = 5000;
const char kLogTag[] = "SmartStickPAN";

bool readDeviceName(uint8_t* eir, char* name, uint8_t& nameLength) {
  if (eir == nullptr) {
    return false;
  }

  uint8_t* value = esp_bt_gap_resolve_eir_data(
      eir, ESP_BT_EIR_TYPE_CMPL_LOCAL_NAME, &nameLength);
  if (value == nullptr) {
    value = esp_bt_gap_resolve_eir_data(
        eir, ESP_BT_EIR_TYPE_SHORT_LOCAL_NAME, &nameLength);
  }
  if (value == nullptr || nameLength > ESP_BT_GAP_MAX_BDNAME_LEN) {
    return false;
  }
  std::memcpy(name, value, nameLength);
  name[nameLength] = '\0';
  return true;
}

uint64_t currentTimeMs() {
  return static_cast<uint64_t>(esp_timer_get_time() / 1000);
}

}

namespace smartstick {
namespace network {

BluetoothPanManager* BluetoothPanManager::instance_ = nullptr;

BluetoothPanManager::BluetoothPanManager()
    : stateMux_(portMUX_INITIALIZER_UNLOCKED),
      localName_{0},
      targetName_{0},
      peerAddress_{0},
      pendingHandle_(ESP_PAN_INVALID_HANDLE),
      started_(false),
      panInitialized_(false),
      discoveryPending_(false),
      discoveryStopped_(false),
      peerFound_(false),
      connectionOpened_(false),
      connectionClosed_(false),
      connectionPending_(false),
      connected_(false),
      retryAtMs_(0) {}

bool BluetoothPanManager::begin(const char* localName, const char* targetName) {
  if (started_ || localName == nullptr || targetName == nullptr ||
      localName[0] == '\0' || targetName[0] == '\0' ||
      std::strlen(localName) >= sizeof(localName_) ||
      std::strlen(targetName) > ESP_BT_GAP_MAX_BDNAME_LEN) {
    if (targetName == nullptr || targetName[0] == '\0') {
      logging::warning(
          "Bluetooth PAN nije pokrenut: nedostaje lokalno konfigurirano ime mobitela.");
    }
    return false;
  }

  std::strncpy(localName_, localName, sizeof(localName_) - 1);
  std::strncpy(targetName_, targetName, sizeof(targetName_) - 1);
  instance_ = this;

  esp_err_t result = esp_bt_controller_mem_release(ESP_BT_MODE_BLE);
  if (result != ESP_OK) {
    ESP_LOGE(kLogTag, "Oslobađanje BLE memorije nije uspjelo: %s",
             esp_err_to_name(result));
    instance_ = nullptr;
    return false;
  }

  esp_bt_controller_config_t controllerConfig =
      BT_CONTROLLER_INIT_CONFIG_DEFAULT();
  result = esp_bt_controller_init(&controllerConfig);
  if (result == ESP_OK) {
    result = esp_bt_controller_enable(ESP_BT_MODE_CLASSIC_BT);
  }
  if (result == ESP_OK) {
    esp_bluedroid_config_t bluedroidConfig = BT_BLUEDROID_INIT_CONFIG_DEFAULT();
    result = esp_bluedroid_init_with_cfg(&bluedroidConfig);
  }
  if (result == ESP_OK) {
    result = esp_bluedroid_enable();
  }
  if (result != ESP_OK) {
    ESP_LOGE(kLogTag, "Bluetooth Classic pokretanje nije uspjelo: %s",
             esp_err_to_name(result));
    instance_ = nullptr;
    return false;
  }

  esp_bt_io_cap_t ioCapability = ESP_BT_IO_CAP_NONE;
  result = esp_bt_gap_set_security_param(
      ESP_BT_SP_IOCAP_MODE, &ioCapability, sizeof(ioCapability));
  if (result == ESP_OK) {
    result = esp_bt_gap_register_callback(gapCallback);
  }
  if (result == ESP_OK) {
    result = esp_pan_register_callback(panCallback);
  }
  if (result != ESP_OK) {
    ESP_LOGE(kLogTag, "Bluetooth PAN povratne funkcije nisu registrirane: %s",
             esp_err_to_name(result));
    instance_ = nullptr;
    return false;
  }

  const uint8_t* bluetoothAddress = esp_bt_dev_get_address();
  result = pan::initialize(bluetoothAddress);
  if (result != ESP_OK) {
    ESP_LOGE(kLogTag, "PAN mrežno sučelje nije moguće pokrenuti: %s",
             esp_err_to_name(result));
    instance_ = nullptr;
    return false;
  }

  esp_pan_cfg_t panConfig = ESP_PAN_DEFAULT_CONFIG();
  panConfig.role = ESP_PAN_ROLE_PANU;
  result = esp_pan_init(&panConfig);
  if (result != ESP_OK) {
    ESP_LOGE(kLogTag, "Bluetooth PAN inicijalizacija nije uspjela: %s",
             esp_err_to_name(result));
    instance_ = nullptr;
    return false;
  }

  started_ = true;
  logging::info("Bluetooth PANU klijent traži konfigurirani mobitel.");
  return true;
}

void BluetoothPanManager::loop() {
  if (!started_) {
    return;
  }

  bool initializePan = false;
  bool startScan = false;
  bool connectToPeer = false;
  bool openConnection = false;
  bool closeConnection = false;
  uint16_t handle = ESP_PAN_INVALID_HANDLE;
  esp_bd_addr_t peerAddress = {};

  portENTER_CRITICAL(&stateMux_);
  initializePan = panInitialized_;
  if (discoveryStopped_ && !peerFound_ && !connectionPending_ && !connected_) {
    discoveryStopped_ = false;
    discoveryPending_ = true;
    retryAtMs_ = currentTimeMs() + kDiscoveryRetryDelayMs;
  }
  if (peerFound_) {
    std::memcpy(peerAddress, peerAddress_, sizeof(peerAddress));
    peerFound_ = false;
    discoveryPending_ = false;
    connectToPeer = true;
  }
  if (connectionOpened_) {
    connectionOpened_ = false;
    openConnection = true;
    handle = pendingHandle_;
    connectionPending_ = false;
  }
  if (connectionClosed_) {
    connectionClosed_ = false;
    closeConnection = true;
    connectionPending_ = false;
  }
  if (initializePan && discoveryPending_ && currentTimeMs() >= retryAtMs_) {
    discoveryPending_ = false;
    startScan = true;
  }
  portEXIT_CRITICAL(&stateMux_);

  if (initializePan) {
    esp_err_t result = esp_bt_gap_set_device_name(localName_);
    if (result == ESP_OK) {
      result = esp_bt_gap_set_scan_mode(
          ESP_BT_CONNECTABLE, ESP_BT_GENERAL_DISCOVERABLE);
    }
    portENTER_CRITICAL(&stateMux_);
    panInitialized_ = false;
    if (result == ESP_OK) {
      discoveryPending_ = true;
      retryAtMs_ = 0;
    }
    portEXIT_CRITICAL(&stateMux_);
    if (result != ESP_OK) {
      ESP_LOGE(kLogTag, "Bluetooth naziv ili vidljivost nisu postavljeni: %s",
               esp_err_to_name(result));
    }
  }

  if (connectToPeer) {
    esp_bt_gap_cancel_discovery();
    const esp_err_t result =
        esp_pan_connect(peerAddress, ESP_PAN_ROLE_PANU, ESP_PAN_ROLE_NAP);
    if (result != ESP_OK) {
      ESP_LOGW(kLogTag, "Bluetooth PAN povezivanje nije uspjelo: %s",
               esp_err_to_name(result));
      portENTER_CRITICAL(&stateMux_);
      discoveryPending_ = true;
      retryAtMs_ = currentTimeMs() + kDiscoveryRetryDelayMs;
      portEXIT_CRITICAL(&stateMux_);
    } else {
      portENTER_CRITICAL(&stateMux_);
      connectionPending_ = true;
      portEXIT_CRITICAL(&stateMux_);
      logging::info("Traži se Bluetooth PAN veza s mobitelom.");
    }
  }

  if (openConnection) {
    pan::setConnected(handle);
    portENTER_CRITICAL(&stateMux_);
    connected_ = true;
    portEXIT_CRITICAL(&stateMux_);
    logging::info("Bluetooth PAN veza je uspostavljena; čeka se IP adresa.");
  }

  if (closeConnection) {
    pan::setDisconnected();
    portENTER_CRITICAL(&stateMux_);
    connected_ = false;
    discoveryPending_ = true;
    retryAtMs_ = currentTimeMs() + kDiscoveryRetryDelayMs;
    portEXIT_CRITICAL(&stateMux_);
    logging::warning("Bluetooth PAN veza je prekinuta.");
  }

  if (startScan) {
    const esp_err_t result = esp_bt_gap_start_discovery(
        ESP_BT_INQ_MODE_GENERAL_INQUIRY, kInquiryLength, 0);
    if (result != ESP_OK) {
      ESP_LOGW(kLogTag, "Bluetooth uređaja nije moguće pretražiti: %s",
               esp_err_to_name(result));
      portENTER_CRITICAL(&stateMux_);
      discoveryPending_ = true;
      retryAtMs_ = currentTimeMs() + kDiscoveryRetryDelayMs;
      portEXIT_CRITICAL(&stateMux_);
    }
  }
}

bool BluetoothPanManager::isConnected() const {
  bool linkConnected = false;
  portENTER_CRITICAL(&stateMux_);
  linkConnected = connected_;
  portEXIT_CRITICAL(&stateMux_);

  if (!linkConnected) {
    return false;
  }
  esp_netif_ip_info_t address = {};
  esp_netif_t* netif = pan::interface();
  return netif != nullptr && esp_netif_get_ip_info(netif, &address) == ESP_OK &&
      address.ip.addr != 0;
}

void BluetoothPanManager::gapCallback(esp_bt_gap_cb_event_t event,
                                      esp_bt_gap_cb_param_t* parameter) {
  if (instance_ != nullptr) {
    instance_->processGapEvent(event, parameter);
  }
}

void BluetoothPanManager::panCallback(esp_pan_cb_event_t event,
                                      esp_pan_cb_param_t* parameter) {
  if (instance_ != nullptr) {
    instance_->processPanEvent(event, parameter);
  }
}

void BluetoothPanManager::processGapEvent(
    esp_bt_gap_cb_event_t event, esp_bt_gap_cb_param_t* parameter) {
  if (event == ESP_BT_GAP_DISC_RES_EVT) {
    for (int index = 0; index < parameter->disc_res.num_prop; ++index) {
      if (parameter->disc_res.prop[index].type != ESP_BT_GAP_DEV_PROP_EIR) {
        continue;
      }

      char discoveredName[ESP_BT_GAP_MAX_BDNAME_LEN + 1] = {};
      uint8_t discoveredNameLength = 0;
      if (!readDeviceName(
              static_cast<uint8_t*>(parameter->disc_res.prop[index].val),
              discoveredName, discoveredNameLength) ||
          discoveredNameLength != std::strlen(targetName_) ||
          std::memcmp(discoveredName, targetName_, discoveredNameLength) != 0) {
        continue;
      }

      portENTER_CRITICAL(&stateMux_);
      if (!peerFound_ && !connectionPending_ && !connected_) {
        std::memcpy(peerAddress_, parameter->disc_res.bda, sizeof(peerAddress_));
        peerFound_ = true;
      }
      portEXIT_CRITICAL(&stateMux_);
      return;
    }
    return;
  }

  if (event == ESP_BT_GAP_DISC_STATE_CHANGED_EVT &&
      parameter->disc_st_chg.state == ESP_BT_GAP_DISCOVERY_STOPPED) {
    portENTER_CRITICAL(&stateMux_);
    discoveryStopped_ = true;
    portEXIT_CRITICAL(&stateMux_);
    return;
  }

  if (event == ESP_BT_GAP_CFM_REQ_EVT) {
    portENTER_CRITICAL(&stateMux_);
    const bool expectedPeer =
        std::memcmp(parameter->cfm_req.bda, peerAddress_,
                    sizeof(peerAddress_)) == 0;
    portEXIT_CRITICAL(&stateMux_);
    const esp_err_t result = esp_bt_gap_ssp_confirm_reply(
        parameter->cfm_req.bda, expectedPeer);
    if (result != ESP_OK) {
      ESP_LOGW(kLogTag, "Bluetooth SSP potvrda nije poslana: %s",
               esp_err_to_name(result));
    } else if (!expectedPeer) {
      ESP_LOGW(kLogTag, "Odbijen Bluetooth SSP zahtjev nepoznatog uređaja.");
    }
    return;
  }

  if (event == ESP_BT_GAP_PIN_REQ_EVT) {
    ESP_LOGW(kLogTag, "Odbijen nesigurni Bluetooth PIN zahtjev bez SSP-a.");
    esp_bt_pin_code_t pinCode = {};
    esp_bt_gap_pin_reply(parameter->pin_req.bda, false, 0, pinCode);
  }
}

void BluetoothPanManager::processPanEvent(
    esp_pan_cb_event_t event, esp_pan_cb_param_t* parameter) {
  switch (event) {
    case ESP_PAN_INIT_EVT:
      if (parameter->init.status == ESP_PAN_SUCCESS) {
        portENTER_CRITICAL(&stateMux_);
        panInitialized_ = true;
        portEXIT_CRITICAL(&stateMux_);
      } else {
        ESP_LOGE(kLogTag, "Bluetooth PAN inicijalizacija nije uspjela (status %d).",
                 parameter->init.status);
      }
      break;

    case ESP_PAN_OPEN_EVT:
      portENTER_CRITICAL(&stateMux_);
      if (parameter->open.status == ESP_PAN_SUCCESS) {
        pendingHandle_ = parameter->open.handle;
        connectionOpened_ = true;
        discoveryPending_ = false;
        discoveryStopped_ = false;
      } else {
        connectionPending_ = false;
        discoveryPending_ = true;
        retryAtMs_ = currentTimeMs() + kDiscoveryRetryDelayMs;
      }
      portEXIT_CRITICAL(&stateMux_);
      if (parameter->open.status != ESP_PAN_SUCCESS) {
        logging::warning("Mobitel nije prihvatio Bluetooth PAN vezu.");
      }
      break;

    case ESP_PAN_CLOSE_EVT:
      portENTER_CRITICAL(&stateMux_);
      connectionClosed_ = true;
      portEXIT_CRITICAL(&stateMux_);
      break;

    case ESP_PAN_DATA_IND_EVT: {
      const esp_err_t result = pan::receive(
          parameter->data_ind.dst, parameter->data_ind.src,
          parameter->data_ind.protocol, parameter->data_ind.data,
          parameter->data_ind.len);
      if (result != ESP_OK) {
        ESP_LOGW(kLogTag, "PAN Ethernet paket nije proslijeđen (greška %s).",
                 esp_err_to_name(result));
      }
      break;
    }

    case ESP_PAN_SET_ROLE_EVT:
    case ESP_PAN_CONG_EVT:
    case ESP_PAN_DEINIT_EVT:
    default:
      break;
  }
}

}
}
