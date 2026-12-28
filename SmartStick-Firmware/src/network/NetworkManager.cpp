#include "NetworkManager.h"

#include <Arduino.h>
#include <WiFi.h>

#include <string.h>

#include "config.h"
#include "utils/Logger.h"

namespace {

struct WifiProfile {
  const char* ssid;
  const char* password;
};

const WifiProfile kProfiles[] = {
    {smartstick::config::kPrimaryWifiSsid, smartstick::config::kPrimaryWifiPassword},
    {smartstick::config::kHotspotWifiSsid, smartstick::config::kHotspotWifiPassword}
};
const unsigned int kProfileCount = sizeof(kProfiles) / sizeof(kProfiles[0]);

bool profileIsConfigured(const WifiProfile& profile) {
  const size_t ssidLength = strlen(profile.ssid);
  const size_t passwordLength = strlen(profile.password);
  return ssidLength > 0 && ssidLength <= 32 &&
      passwordLength >= 8 && passwordLength <= 64;
}

}

namespace smartstick {
namespace network {

NetworkManager::NetworkManager()
    : started_(false),
      hasConfiguredProfile_(false),
      connecting_(false),
      wasConnected_(false),
      nextProfileIndex_(0),
      attemptStartedAt_(0),
      retryAt_(0) {}

bool NetworkManager::begin() {
  if (started_) {
    return hasConfiguredProfile_;
  }

  started_ = true;
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(false);

  for (unsigned int index = 0; index < kProfileCount; ++index) {
    hasConfiguredProfile_ = hasConfiguredProfile_ || profileIsConfigured(kProfiles[index]);
  }

  if (!hasConfiguredProfile_) {
    logging::warning("Nema valjanog Wi-Fi profila; provjerite lokalnu secrets.h datoteku.");
    return false;
  }

  retryAt_ = millis();
  return true;
}

void NetworkManager::loop() {
  if (!started_ || !hasConfiguredProfile_) {
    return;
  }

  const unsigned long now = millis();
  if (WiFi.status() == WL_CONNECTED) {
    if (!wasConnected_) {
      logging::info("Wi-Fi veza je uspostavljena.");
    }
    wasConnected_ = true;
    connecting_ = false;
    return;
  }

  if (wasConnected_) {
    wasConnected_ = false;
    connecting_ = false;
    retryAt_ = now + config::kNetworkRetryDelayMs;
    logging::warning("Wi-Fi veza je prekinuta; pokušat će se ponovno povezivanje.");
  }

  if (connecting_ && now - attemptStartedAt_ >= config::kNetworkConnectTimeoutMs) {
    connecting_ = false;
    retryAt_ = now + config::kNetworkRetryDelayMs;
    logging::warning("Pokušaj Wi-Fi povezivanja je istekao.");
  }

  if (!connecting_ && static_cast<int32_t>(now - retryAt_) >= 0) {
    startNextProfile(now);
  }
}

bool NetworkManager::isConnected() const {
  return started_ && WiFi.status() == WL_CONNECTED;
}

void NetworkManager::startNextProfile(unsigned long now) {
  for (unsigned int attempt = 0; attempt < kProfileCount; ++attempt) {
    const unsigned int profileIndex = (nextProfileIndex_ + attempt) % kProfileCount;
    const WifiProfile& profile = kProfiles[profileIndex];
    if (!profileIsConfigured(profile)) {
      continue;
    }

    WiFi.disconnect(false, false);
    WiFi.begin(profile.ssid, profile.password);
    nextProfileIndex_ = (profileIndex + 1) % kProfileCount;
    attemptStartedAt_ = now;
    connecting_ = true;

    if (profileIndex == 0) {
      logging::info("Pokušava se primarna Wi-Fi mreža.");
    } else {
      logging::info("Pokušava se zamjenska mobilna pristupna točka.");
    }
    return;
  }

  hasConfiguredProfile_ = false;
  logging::error("Nije pronađen valjan Wi-Fi profil.");
}

}
}
