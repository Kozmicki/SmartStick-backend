#include "NetworkManager.h"

#include <cstring>

#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"

#include "config.h"
#include "network/PanNetif.h"
#include "utils/Logger.h"

namespace {

struct WifiProfile {
  const char* ssid;
  const char* password;
};

const WifiProfile kProfiles[] = {
    {smartstick::config::kPrimaryWifiSsid,
     smartstick::config::kPrimaryWifiPassword},
    {smartstick::config::kHotspotWifiSsid,
     smartstick::config::kHotspotWifiPassword}};
constexpr size_t kProfileCount = sizeof(kProfiles) / sizeof(kProfiles[0]);

bool profileIsConfigured(const WifiProfile& profile) {
  const size_t ssidLength = std::strlen(profile.ssid);
  const size_t passwordLength = std::strlen(profile.password);
  return ssidLength > 0 && ssidLength <= 32 &&
      passwordLength >= 8 && passwordLength <= 64;
}

uint64_t currentTimeMs() {
  return static_cast<uint64_t>(esp_timer_get_time() / 1000);
}

}

namespace smartstick {
namespace network {

NetworkManager::NetworkManager()
    : started_(false),
      hasConfiguredProfile_(false),
      connecting_(false),
      wifiConnected_(false),
      wifiGotIpEvent_(false),
      wifiDisconnectedEvent_(false),
      wasPanConnected_(false),
      eventMux_(portMUX_INITIALIZER_UNLOCKED),
      wifiNetif_(nullptr),
      bluetoothPanManager_(),
      nextProfileIndex_(0),
      attemptStartedAtMs_(0),
      retryAtMs_(0) {}

bool NetworkManager::begin(const char* deviceName) {
  if (started_ || deviceName == nullptr) {
    return false;
  }
  started_ = true;

  bool wifiStarted = false;
  if (hasWifiProfile()) {
    wifiNetif_ = esp_netif_create_default_wifi_sta();
    if (wifiNetif_ == nullptr) {
      logging::error("Wi-Fi STA mrežno sučelje nije moguće stvoriti.");
    } else {
      esp_err_t result = esp_netif_set_hostname(wifiNetif_, deviceName);
      if (result != ESP_OK) {
        logging::error("Wi-Fi hostname nije moguće postaviti.");
      }

      wifi_init_config_t wifiConfig = WIFI_INIT_CONFIG_DEFAULT();
      result = esp_wifi_init(&wifiConfig);
      if (result == ESP_OK) {
        result = esp_event_handler_register(
            WIFI_EVENT, ESP_EVENT_ANY_ID, wifiEventHandler, this);
      }
      if (result == ESP_OK) {
        result = esp_event_handler_register(
            IP_EVENT, IP_EVENT_STA_GOT_IP, wifiEventHandler, this);
      }
      if (result == ESP_OK) {
        result = esp_wifi_set_mode(WIFI_MODE_STA);
      }
      if (result == ESP_OK) {
        result = esp_wifi_start();
      }
      if (result == ESP_OK) {
        wifiStarted = true;
        hasConfiguredProfile_ = true;
        retryAtMs_ = currentTimeMs();
      } else {
        logging::error("Wi-Fi STA pokretanje nije uspjelo.");
      }
    }
  }

  const bool panStarted = bluetoothPanManager_.begin(deviceName);
  if (!panStarted) {
    logging::error("Bluetooth PAN klijent nije moguće pokrenuti.");
  }
  if (!wifiStarted && !panStarted) {
    logging::warning(
        "Nije moguće pokrenuti Wi-Fi ni Bluetooth PAN.");
    return false;
  }
  return true;
}

void NetworkManager::loop() {
  if (!started_) {
    return;
  }

  bluetoothPanManager_.loop();
  const uint64_t now = currentTimeMs();
  bool wifiGotIp = false;
  bool wifiDisconnected = false;
  portENTER_CRITICAL(&eventMux_);
  wifiGotIp = wifiGotIpEvent_;
  wifiDisconnected = wifiDisconnectedEvent_;
  wifiGotIpEvent_ = false;
  wifiDisconnectedEvent_ = false;
  portEXIT_CRITICAL(&eventMux_);

  if (wifiGotIp) {
    portENTER_CRITICAL(&eventMux_);
    wifiConnected_ = true;
    portEXIT_CRITICAL(&eventMux_);
    connecting_ = false;
    if (!bluetoothPanManager_.isConnected()) {
      const esp_err_t result = esp_netif_set_default_netif(wifiNetif_);
      if (result != ESP_OK) {
        logging::error("Wi-Fi sučelje nije postavljeno kao zadani mrežni put.");
      }
    }
    logging::info("Wi-Fi veza je uspostavljena.");
  }
  if (wifiDisconnected) {
    portENTER_CRITICAL(&eventMux_);
    const bool wasConnected = wifiConnected_;
    wifiConnected_ = false;
    portEXIT_CRITICAL(&eventMux_);
    connecting_ = false;
    retryAtMs_ = now + config::kNetworkRetryDelayMs;
    if (bluetoothPanManager_.isConnected()) {
      esp_netif_t* panInterface = pan::interface();
      if (panInterface != nullptr &&
          esp_netif_set_default_netif(panInterface) != ESP_OK) {
        logging::error("PAN sučelje nije postavljeno kao zadani mrežni put.");
      }
    }
    logging::warning(wasConnected
        ? "Wi-Fi veza je prekinuta; koristi se dostupna veza ili slijedi ponovno povezivanje."
        : "Wi-Fi profil nije dostupan; slijedi ponovni pokušaj.");
  }

  const bool panConnected = bluetoothPanManager_.isConnected();
  if (!wasPanConnected_ && panConnected) {
    logging::info("Bluetooth PAN je dobio IP adresu.");
  }
  if (wasPanConnected_ && !panConnected && wifiConnected_ &&
      esp_netif_set_default_netif(wifiNetif_) != ESP_OK) {
    logging::error("Wi-Fi sučelje nije postavljeno nakon prekida PAN veze.");
  }
  wasPanConnected_ = panConnected;

  if (connecting_ &&
      now - attemptStartedAtMs_ >= config::kNetworkConnectTimeoutMs) {
    connecting_ = false;
    retryAtMs_ = now + config::kNetworkRetryDelayMs;
    logging::warning("Pokušaj Wi-Fi povezivanja je istekao.");
  }

  if (hasConfiguredProfile_ && wifiNetif_ != nullptr && !wifiConnected_ &&
      !connecting_ &&
      now >= retryAtMs_) {
    startNextProfile(now);
  }
}

bool NetworkManager::isConnected() const {
  bool wifiConnected = false;
  portENTER_CRITICAL(&eventMux_);
  wifiConnected = wifiConnected_;
  portEXIT_CRITICAL(&eventMux_);
  return wifiConnected || bluetoothPanManager_.isConnected();
}

bool NetworkManager::hasWifiProfile() const {
  for (size_t index = 0; index < kProfileCount; ++index) {
    if (profileIsConfigured(kProfiles[index])) {
      return true;
    }
  }
  return false;
}

bool NetworkManager::startNextProfile(uint64_t nowMs) {
  for (size_t attempt = 0; attempt < kProfileCount; ++attempt) {
    const size_t profileIndex =
        (nextProfileIndex_ + attempt) % kProfileCount;
    const WifiProfile& profile = kProfiles[profileIndex];
    if (!profileIsConfigured(profile)) {
      continue;
    }

    wifi_config_t wifiConfig = {};
    const size_t ssidLength = std::strlen(profile.ssid);
    const size_t passwordLength = std::strlen(profile.password);
    std::memcpy(wifiConfig.sta.ssid, profile.ssid, ssidLength);
    std::memcpy(wifiConfig.sta.password, profile.password, passwordLength);
    wifiConfig.sta.threshold.authmode = WIFI_AUTH_OPEN;

    esp_err_t result = esp_wifi_set_config(WIFI_IF_STA, &wifiConfig);
    if (result == ESP_OK) {
      result = esp_wifi_connect();
    }
    if (result != ESP_OK) {
      logging::warning("Pokušaj Wi-Fi povezivanja nije moguće pokrenuti.");
      nextProfileIndex_ = (profileIndex + 1) % kProfileCount;
      retryAtMs_ = nowMs + config::kNetworkRetryDelayMs;
      return false;
    }

    nextProfileIndex_ = (profileIndex + 1) % kProfileCount;
    attemptStartedAtMs_ = nowMs;
    connecting_ = true;
    logging::info(profileIndex == 0
        ? "Pokušava se primarna Wi-Fi mreža."
        : "Pokušava se zamjenska mobilna pristupna točka.");
    return true;
  }

  hasConfiguredProfile_ = false;
  logging::error("Nije pronađen valjan Wi-Fi profil.");
  return false;
}

void NetworkManager::wifiEventHandler(void* argument,
                                      esp_event_base_t eventBase,
                                      int32_t eventId, void* eventData) {
  static_cast<NetworkManager*>(argument)->handleWifiEvent(
      eventBase, eventId, eventData);
}

void NetworkManager::handleWifiEvent(esp_event_base_t eventBase,
                                     int32_t eventId, void*) {
  if (eventBase == IP_EVENT && eventId == IP_EVENT_STA_GOT_IP) {
    portENTER_CRITICAL(&eventMux_);
    wifiGotIpEvent_ = true;
    wifiDisconnectedEvent_ = false;
    portEXIT_CRITICAL(&eventMux_);
    return;
  }

  if (eventBase == WIFI_EVENT && eventId == WIFI_EVENT_STA_DISCONNECTED) {
    portENTER_CRITICAL(&eventMux_);
    wifiDisconnectedEvent_ = true;
    wifiGotIpEvent_ = false;
    portEXIT_CRITICAL(&eventMux_);
  }
}

}
}
