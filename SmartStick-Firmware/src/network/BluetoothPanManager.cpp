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
#include "platform/Preferences.h"
#include "utils/Logger.h"

namespace {

constexpr uint64_t kConnectionRetryDelayMs = 5000;
constexpr uint8_t kInquiryLength = 8;
const char kPreferencesNamespace[] = "smartstick_pan";
const char kPeerAddressKey[] = "peer_address";
const char kTargetPeerKey[] = "target_peer";
const char kLogTag[] = "SmartStickPAN";

int hexValue(char value) {
  if (value >= '0' && value <= '9') {
    return value - '0';
  }
  if (value >= 'A' && value <= 'F') {
    return value - 'A' + 10;
  }
  if (value >= 'a' && value <= 'f') {
    return value - 'a' + 10;
  }
  return -1;
}

bool loadPeerAddress(esp_bd_addr_t peerAddress, const char* targetName) {
  Preferences preferences;
  if (!preferences.begin(kPreferencesNamespace, true)) {
    return false;
  }

  char encodedAddress[14 + ESP_BT_GAP_MAX_BDNAME_LEN] = {};
  const size_t storedLength = preferences.getString(
      targetName[0] == '\0' ? kPeerAddressKey : kTargetPeerKey,
      encodedAddress, sizeof(encodedAddress));
  preferences.end();
  const size_t length = std::strlen(encodedAddress);
  if (storedLength == 0 || length < 12 ||
      (targetName[0] == '\0' && length != 12) ||
      (targetName[0] != '\0' &&
       (length < 14 || encodedAddress[12] != '|' ||
        std::strcmp(encodedAddress + 13, targetName) != 0))) {
    return false;
  }

  for (size_t index = 0; index < ESP_BD_ADDR_LEN; ++index) {
    const int high = hexValue(encodedAddress[index * 2]);
    const int low = hexValue(encodedAddress[index * 2 + 1]);
    if (high < 0 || low < 0) {
      return false;
    }
    peerAddress[index] = static_cast<uint8_t>((high << 4) | low);
  }
  return true;
}

bool savePeerAddress(const esp_bd_addr_t peerAddress, const char* targetName) {
  static const char kHexDigits[] = "0123456789ABCDEF";
  char encodedAddress[14 + ESP_BT_GAP_MAX_BDNAME_LEN] = {};
  for (size_t index = 0; index < ESP_BD_ADDR_LEN; ++index) {
    encodedAddress[index * 2] = kHexDigits[peerAddress[index] >> 4];
    encodedAddress[index * 2 + 1] = kHexDigits[peerAddress[index] & 0x0F];
  }
  if (targetName[0] != '\0') {
    encodedAddress[12] = '|';
    std::memcpy(encodedAddress + 13, targetName, std::strlen(targetName) + 1);
  }

  Preferences preferences;
  if (!preferences.begin(kPreferencesNamespace)) {
    return false;
  }
  const bool saved = preferences.putString(
      targetName[0] == '\0' ? kPeerAddressKey : kTargetPeerKey,
      encodedAddress) == std::strlen(encodedAddress);
  preferences.end();
  return saved;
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
      activePeerAddress_{0},
      openedPeerAddress_{0},
      pendingHandle_(ESP_PAN_INVALID_HANDLE),
      activeHandle_(ESP_PAN_INVALID_HANDLE),
      closedHandle_(ESP_PAN_INVALID_HANDLE),
      openedStatus_(ESP_PAN_FAILURE),
      started_(false),
      panInitialized_(false),
      panReady_(false),
      peerAddressValid_(false),
      peerAddressNeedsSave_(false),
      discoveryActive_(false),
      discoveryCancelRequested_(false),
      connectionOpened_(false),
      connectionClosed_(false),
      connectionPending_(false),
      disconnectPending_(false),
      connected_(false),
      retryAtMs_(0) {}

bool BluetoothPanManager::begin(const char* localName) {
  if (started_ || localName == nullptr || localName[0] == '\0' ||
      std::strlen(config::kPanTargetName) > ESP_BT_GAP_MAX_BDNAME_LEN ||
      std::strlen(localName) >= sizeof(localName_)) {
    logging::error("Neispravan naziv SmartSticka ili ciljnog Bluetooth uređaja.");
    return false;
  }

  std::strncpy(localName_, localName, sizeof(localName_) - 1);
  std::strcpy(targetName_, config::kPanTargetName);
  peerAddressValid_ = loadPeerAddress(peerAddress_, targetName_);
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
  logging::info(targetName_[0] != '\0'
      ? "Bluetooth PAN je pokrenut; traži se konfigurirani mobitel."
      : "Bluetooth PAN je pokrenut; čeka se uparivanje s mobitelom.");
  return true;
}

void BluetoothPanManager::loop() {
  if (!started_) {
    return;
  }

  bool initializePan = false;
  bool openConnection = false;
  bool closeConnection = false;
  bool persistPeerAddress = false;
  bool cancelDiscovery = false;
  esp_pan_status_t openedStatus = ESP_PAN_FAILURE;
  uint16_t openedHandle = ESP_PAN_INVALID_HANDLE;
  uint16_t closedHandle = ESP_PAN_INVALID_HANDLE;
  esp_bd_addr_t openedPeerAddress = {};
  esp_bd_addr_t selectedPeerAddress = {};
  uint16_t activeHandle = ESP_PAN_INVALID_HANDLE;
  uint64_t now = currentTimeMs();

  portENTER_CRITICAL(&stateMux_);
  if (panInitialized_) {
    panInitialized_ = false;
    initializePan = true;
  }
  if (connectionOpened_) {
    connectionOpened_ = false;
    openConnection = true;
    openedStatus = openedStatus_;
    openedHandle = pendingHandle_;
    std::memcpy(openedPeerAddress, openedPeerAddress_,
                sizeof(openedPeerAddress));
  }
  if (connectionClosed_) {
    connectionClosed_ = false;
    closeConnection = true;
    closedHandle = closedHandle_;
  }
  if (peerAddressNeedsSave_) {
    peerAddressNeedsSave_ = false;
    persistPeerAddress = true;
    std::memcpy(selectedPeerAddress, peerAddress_, sizeof(peerAddress_));
  }
  if (discoveryCancelRequested_) {
    discoveryCancelRequested_ = false;
    cancelDiscovery = discoveryActive_;
  }
  portEXIT_CRITICAL(&stateMux_);

  if (openConnection && closeConnection && openedHandle == closedHandle) {
    openConnection = false;
  }

  if (initializePan) {
    esp_err_t result = esp_bt_gap_set_device_name(localName_);
    if (result == ESP_OK) {
      result = esp_bt_gap_set_scan_mode(
          ESP_BT_CONNECTABLE, ESP_BT_GENERAL_DISCOVERABLE);
    }
    portENTER_CRITICAL(&stateMux_);
    if (result == ESP_OK) {
      panReady_ = true;
    }
    portEXIT_CRITICAL(&stateMux_);
    if (result != ESP_OK) {
      ESP_LOGE(kLogTag, "Bluetooth naziv ili vidljivost nisu postavljeni: %s",
               esp_err_to_name(result));
    }
  }

  if (persistPeerAddress && !savePeerAddress(selectedPeerAddress, targetName_)) {
    logging::error(
        "Odabrani Bluetooth mobitel nije moguće spremiti u NVS.");
  }

  if (cancelDiscovery) {
    const esp_err_t result = esp_bt_gap_cancel_discovery();
    if (result != ESP_OK) {
      ESP_LOGW(kLogTag, "Bluetooth pretragu nije moguće zaustaviti: %s",
               esp_err_to_name(result));
    }
  }

  if (closeConnection) {
    bool wasConnected = false;
    bool selectedPeerChanged = false;
    portENTER_CRITICAL(&stateMux_);
    wasConnected = connected_;
    selectedPeerChanged = peerAddressValid_ &&
        std::memcmp(activePeerAddress_, peerAddress_,
                    sizeof(activePeerAddress_)) != 0;
    connected_ = false;
    connectionPending_ = false;
    disconnectPending_ = false;
    activeHandle_ = ESP_PAN_INVALID_HANDLE;
    if (peerAddressValid_) {
      retryAtMs_ = selectedPeerChanged ? now : now + kConnectionRetryDelayMs;
    }
    portEXIT_CRITICAL(&stateMux_);
    if (wasConnected) {
      pan::setDisconnected();
    }
    logging::warning("Bluetooth PAN veza je prekinuta.");
  }

  if (openConnection) {
    if (openedStatus == ESP_PAN_SUCCESS) {
      bool selectedPeerMatches = false;
      portENTER_CRITICAL(&stateMux_);
      selectedPeerMatches = peerAddressValid_ &&
          std::memcmp(openedPeerAddress, peerAddress_,
                      sizeof(peerAddress_)) == 0;
      if (selectedPeerMatches) {
        connectionPending_ = false;
        connected_ = true;
        disconnectPending_ = false;
        activeHandle_ = openedHandle;
        std::memcpy(activePeerAddress_, openedPeerAddress,
                    sizeof(activePeerAddress_));
      } else {
        connectionPending_ = false;
        connected_ = true;
        disconnectPending_ = true;
        activeHandle_ = openedHandle;
        std::memcpy(activePeerAddress_, openedPeerAddress,
                    sizeof(activePeerAddress_));
      }
      portEXIT_CRITICAL(&stateMux_);

      if (selectedPeerMatches) {
        pan::setConnected(openedHandle);
        logging::info(
            "PAN veza s odabranim mobitelom je uspostavljena; čeka se IP adresa.");
      } else {
        const esp_err_t result = esp_pan_disconnect(openedHandle);
        if (result != ESP_OK) {
          portENTER_CRITICAL(&stateMux_);
          disconnectPending_ = false;
          retryAtMs_ = now + kConnectionRetryDelayMs;
          portEXIT_CRITICAL(&stateMux_);
          ESP_LOGE(kLogTag, "Neželjenu PAN vezu nije moguće prekinuti: %s",
                   esp_err_to_name(result));
        }
      }
    } else {
      portENTER_CRITICAL(&stateMux_);
      connectionPending_ = false;
      disconnectPending_ = false;
      retryAtMs_ = now + kConnectionRetryDelayMs;
      portEXIT_CRITICAL(&stateMux_);
      logging::warning(
          "Odabrani mobitel nije prihvatio Bluetooth PAN vezu; slijedi ponovni pokušaj.");
    }
  }

  bool disconnectActive = false;
  bool connectToPeer = false;
  bool startDiscovery = false;
  portENTER_CRITICAL(&stateMux_);
  if (connected_ && peerAddressValid_ && !disconnectPending_ &&
      std::memcmp(activePeerAddress_, peerAddress_,
                  sizeof(activePeerAddress_)) != 0 &&
      now >= retryAtMs_) {
    disconnectPending_ = true;
    activeHandle = activeHandle_;
    disconnectActive = true;
  } else if (panReady_ && !peerAddressValid_ && targetName_[0] != '\0' &&
             !discoveryActive_ && !connected_ && !connectionPending_ &&
             now >= retryAtMs_) {
    discoveryActive_ = true;
    startDiscovery = true;
  } else if (panReady_ && peerAddressValid_ && !discoveryActive_ && !connected_ &&
             !connectionPending_ && !disconnectPending_ &&
             now >= retryAtMs_) {
    std::memcpy(selectedPeerAddress, peerAddress_, sizeof(peerAddress_));
    connectionPending_ = true;
    connectToPeer = true;
  }
  portEXIT_CRITICAL(&stateMux_);

  if (startDiscovery) {
    const esp_err_t result = esp_bt_gap_start_discovery(
        ESP_BT_INQ_MODE_GENERAL_INQUIRY, kInquiryLength, 0);
    if (result != ESP_OK) {
      portENTER_CRITICAL(&stateMux_);
      discoveryActive_ = false;
      retryAtMs_ = now + kConnectionRetryDelayMs;
      portEXIT_CRITICAL(&stateMux_);
      ESP_LOGW(kLogTag, "Bluetooth pretraga nije uspjela: %s",
               esp_err_to_name(result));
    } else {
      logging::info("Traži se odabrani mobitel; otvori Bluetooth postavke na njemu.");
    }
  }

  if (disconnectActive) {
    const esp_err_t result = esp_pan_disconnect(activeHandle);
    if (result != ESP_OK) {
      portENTER_CRITICAL(&stateMux_);
      disconnectPending_ = false;
      retryAtMs_ = now + kConnectionRetryDelayMs;
      portEXIT_CRITICAL(&stateMux_);
      ESP_LOGE(kLogTag, "Vezu s prethodnim mobitelom nije moguće prekinuti: %s",
               esp_err_to_name(result));
    }
  }

  if (connectToPeer) {
    const esp_err_t result = esp_pan_connect(
        selectedPeerAddress, ESP_PAN_ROLE_PANU, ESP_PAN_ROLE_NAP);
    if (result != ESP_OK) {
      portENTER_CRITICAL(&stateMux_);
      connectionPending_ = false;
      retryAtMs_ = now + kConnectionRetryDelayMs;
      portEXIT_CRITICAL(&stateMux_);
      ESP_LOGW(kLogTag, "Bluetooth PAN povezivanje nije uspjelo: %s",
               esp_err_to_name(result));
    } else {
      logging::info("Povezujem se s mobitelom koji je odabrao SmartStick.");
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
  if (event == ESP_BT_GAP_DISC_RES_EVT && targetName_[0] != '\0') {
    const size_t targetLength = std::strlen(targetName_);
    bool matches = false;
    for (int index = 0; index < parameter->disc_res.num_prop; ++index) {
      const esp_bt_gap_dev_prop_t& property = parameter->disc_res.prop[index];
      const uint8_t* name = nullptr;
      size_t length = 0;
      if (property.type == ESP_BT_GAP_DEV_PROP_BDNAME && property.val != nullptr) {
        name = static_cast<const uint8_t*>(property.val);
        length = static_cast<size_t>(property.len);
        if (length > 0 && name[length - 1] == '\0') {
          --length;
        }
      } else if (property.type == ESP_BT_GAP_DEV_PROP_EIR && property.val != nullptr) {
        uint8_t eirLength = 0;
        name = esp_bt_gap_resolve_eir_data(static_cast<uint8_t*>(property.val),
            ESP_BT_EIR_TYPE_CMPL_LOCAL_NAME, &eirLength);
        length = eirLength;
      }
      if (name != nullptr && length == targetLength &&
          std::memcmp(name, targetName_, length) == 0) {
        matches = true;
        break;
      }
    }
    if (matches) {
      portENTER_CRITICAL(&stateMux_);
      if (discoveryActive_ && !peerAddressValid_) {
        std::memcpy(peerAddress_, parameter->disc_res.bda, sizeof(peerAddress_));
        peerAddressValid_ = true;
        discoveryCancelRequested_ = true;
      }
      portEXIT_CRITICAL(&stateMux_);
    }
    return;
  }

  if (event == ESP_BT_GAP_DISC_STATE_CHANGED_EVT &&
      parameter->disc_st_chg.state == ESP_BT_GAP_DISCOVERY_STOPPED) {
    portENTER_CRITICAL(&stateMux_);
    discoveryActive_ = false;
    if (!peerAddressValid_) {
      retryAtMs_ = currentTimeMs() + kConnectionRetryDelayMs;
    }
    portEXIT_CRITICAL(&stateMux_);
    return;
  }

  if (event == ESP_BT_GAP_AUTH_CMPL_EVT) {
    if (parameter->auth_cmpl.stat != ESP_BT_STATUS_SUCCESS) {
      logging::warning("Bluetooth uparivanje s odabranim mobitelom nije uspjelo.");
      return;
    }

    portENTER_CRITICAL(&stateMux_);
    if (targetName_[0] != '\0' &&
        (!peerAddressValid_ ||
         std::memcmp(peerAddress_, parameter->auth_cmpl.bda,
                     sizeof(peerAddress_)) != 0)) {
      portEXIT_CRITICAL(&stateMux_);
      logging::warning("Zanemareno uparivanje s uređajem koji nije odabrani cilj.");
      return;
    }
    if (!peerAddressValid_ ||
        std::memcmp(peerAddress_, parameter->auth_cmpl.bda,
                    sizeof(peerAddress_)) != 0) {
      std::memcpy(peerAddress_, parameter->auth_cmpl.bda,
                  sizeof(peerAddress_));
      peerAddressValid_ = true;
      retryAtMs_ = 0;
    }
    peerAddressNeedsSave_ = true;
    portEXIT_CRITICAL(&stateMux_);
    logging::info("Bluetooth uparivanje s odabranim mobitelom je uspješno.");
    return;
  }

  if (event == ESP_BT_GAP_CFM_REQ_EVT) {
    portENTER_CRITICAL(&stateMux_);
    const bool allowed = targetName_[0] == '\0' ||
        (peerAddressValid_ &&
         std::memcmp(peerAddress_, parameter->cfm_req.bda,
                     sizeof(peerAddress_)) == 0);
    portEXIT_CRITICAL(&stateMux_);
    const esp_err_t result =
        esp_bt_gap_ssp_confirm_reply(parameter->cfm_req.bda, allowed);
    if (result != ESP_OK) {
      ESP_LOGW(kLogTag, "Bluetooth SSP potvrda nije poslana: %s",
               esp_err_to_name(result));
    } else if (allowed) {
      logging::info("Prihvaćen zahtjev za uparivanje koji je pokrenuo mobitel.");
    } else {
      logging::warning("Odbijen zahtjev neodabranog Bluetooth uređaja.");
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
      pendingHandle_ = parameter->open.handle;
      openedStatus_ = parameter->open.status;
      std::memcpy(openedPeerAddress_, parameter->open.remote_bda,
                  sizeof(openedPeerAddress_));
      connectionOpened_ = true;
      portEXIT_CRITICAL(&stateMux_);
      if (parameter->open.status != ESP_PAN_SUCCESS) {
        logging::warning(
            "Odabrani mobitel nije prihvatio Bluetooth PAN vezu.");
      }
      break;

    case ESP_PAN_CLOSE_EVT:
      portENTER_CRITICAL(&stateMux_);
      connectionClosed_ = true;
      closedHandle_ = parameter->close.handle;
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
