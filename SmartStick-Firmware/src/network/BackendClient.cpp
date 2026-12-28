#include "BackendClient.h"

#include <HTTPClient.h>
#include <WiFiClient.h>

#include <stdio.h>
#include <string.h>

#include "config.h"
#include "network/PrivateIpv4.h"
#include "utils/Logger.h"

namespace {

const char kDeviceStatusPath[] = "/api/device/status";
const size_t kDeviceTokenLength = 43;

bool isValidDeviceToken(const char* token) {
  if (token == nullptr || strlen(token) != kDeviceTokenLength) {
    return false;
  }

  for (size_t index = 0; index < kDeviceTokenLength; ++index) {
    const char value = token[index];
    if (!((value >= 'A' && value <= 'Z') || (value >= 'a' && value <= 'z') ||
          (value >= '0' && value <= '9') || value == '_' || value == '-')) {
      return false;
    }
  }
  return true;
}

}

namespace smartstick {
namespace network {

BackendClient::BackendClient(const NetworkManager& networkManager)
    : networkManager_(networkManager), configured_(false) {}

bool BackendClient::begin() {
  if (!isPrivateIpv4Address(config::kBackendHost) ||
      config::kBackendPort == 0 || config::kBackendPort > 65535) {
    logging::error("Lokalni poslužitelj mora imati valjanu privatnu IPv4 adresu i port.");
    return false;
  }

  if (!isValidDeviceToken(config::kDeviceToken)) {
    logging::error("Token uređaja nije konfiguriran ili nije valjan.");
    return false;
  }

  configured_ = true;
  logging::info("Lokalni poslužitelj je konfiguriran.");
  return true;
}

bool BackendClient::checkConnection() {
  if (!configured_ || !networkManager_.isConnected()) {
    return false;
  }

  char url[96];
  const int urlLength = snprintf(
      url, sizeof(url), "http://%s:%u%s",
      config::kBackendHost, config::kBackendPort, kDeviceStatusPath);
  if (urlLength < 0 || static_cast<size_t>(urlLength) >= sizeof(url)) {
    logging::error("Adresa lokalnog poslužitelja je preduga.");
    return false;
  }

  char authorization[sizeof("Bearer ") + kDeviceTokenLength];
  const int authorizationLength = snprintf(
      authorization, sizeof(authorization), "Bearer %s", config::kDeviceToken);
  if (authorizationLength < 0 ||
      static_cast<size_t>(authorizationLength) >= sizeof(authorization)) {
    logging::error("Nije moguće pripremiti autentifikaciju uređaja.");
    return false;
  }

  WiFiClient client;
  HTTPClient http;
  http.setTimeout(config::kBackendTimeoutMs);
  http.setConnectTimeout(config::kBackendTimeoutMs);
  http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
  if (!http.begin(client, url)) {
    logging::error("Nije moguće pokrenuti HTTP provjeru lokalnog poslužitelja.");
    return false;
  }

  http.addHeader("Authorization", authorization);
  http.addHeader("Accept", "application/json");
  const int responseCode = http.GET();
  http.end();

  if (responseCode == HTTP_CODE_OK) {
    logging::info("Veza s lokalnim poslužiteljem i autentifikacija uređaja su potvrđene.");
    return true;
  }

  char errorMessage[96];
  if (responseCode == HTTP_CODE_UNAUTHORIZED) {
    snprintf(errorMessage, sizeof(errorMessage),
        "Poslužitelj je odbio uređaj; provjerite token, aktivnost i dodjelu uređaja.");
  } else {
    snprintf(errorMessage, sizeof(errorMessage),
        "Provjera lokalnog poslužitelja nije uspjela; HTTP rezultat: %d.", responseCode);
  }
  logging::warning(errorMessage);
  return false;
}

}
}
