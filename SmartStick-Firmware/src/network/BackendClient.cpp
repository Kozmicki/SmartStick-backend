#include "BackendClient.h"

#include <HTTPClient.h>
#include <WiFiClient.h>

#include <cmath>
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

bool beginDeviceRequest(HTTPClient& http, WiFiClient& client, const char* path) {
  char url[96];
  const int urlLength = snprintf(
      url, sizeof(url), "http://%s:%u%s",
      smartstick::config::kBackendHost, smartstick::config::kBackendPort, path);
  if (urlLength < 0 || static_cast<size_t>(urlLength) >= sizeof(url)) {
    return false;
  }

  char authorization[sizeof("Bearer ") + kDeviceTokenLength];
  const int authorizationLength = snprintf(
      authorization, sizeof(authorization), "Bearer %s", smartstick::config::kDeviceToken);
  if (authorizationLength < 0 ||
      static_cast<size_t>(authorizationLength) >= sizeof(authorization)) {
    return false;
  }

  http.setTimeout(smartstick::config::kBackendTimeoutMs);
  http.setConnectTimeout(smartstick::config::kBackendTimeoutMs);
  http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
  if (!http.begin(client, url)) {
    return false;
  }

  http.addHeader("Authorization", authorization);
  http.addHeader("Accept", "application/json");
  return true;
}

bool validFix(const smartstick::gps::GpsFix& fix) {
  const bool validSource = fix.source == smartstick::gps::GpsFixSource::Device ||
      fix.source == smartstick::gps::GpsFixSource::Simulation;
  return validSource &&
      std::isfinite(fix.latitude) && fix.latitude >= -90.0 && fix.latitude <= 90.0 &&
      std::isfinite(fix.longitude) && fix.longitude >= -180.0 && fix.longitude <= 180.0 &&
      std::isfinite(fix.accuracyMeters) && fix.accuracyMeters >= 0.0 &&
      fix.accuracyMeters <= 100000.0 &&
      std::isfinite(fix.speedMetersPerSecond) && fix.speedMetersPerSecond >= 0.0 &&
      fix.speedMetersPerSecond <= 100000.0 &&
      std::isfinite(fix.headingDegrees) && fix.headingDegrees >= 0.0 &&
      fix.headingDegrees <= 360.0;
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

  WiFiClient client;
  HTTPClient http;
  if (!beginDeviceRequest(http, client, kDeviceStatusPath)) {
    logging::error("Nije moguće pokrenuti HTTP provjeru lokalnog poslužitelja.");
    return false;
  }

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

bool BackendClient::sendLocation(const gps::GpsFix& fix) {
  if (!configured_ || !networkManager_.isConnected()) {
    return false;
  }

  if (!validFix(fix)) {
    logging::error("GPS točka nije valjana; telemetrija nije poslana.");
    return false;
  }

  const char* source = fix.source == gps::GpsFixSource::Simulation
      ? "simulation"
      : "device";
  char payload[192];
  const int payloadLength = snprintf(
      payload, sizeof(payload),
      "{\"location\":{\"latitude\":%.7f,\"longitude\":%.7f,"
      "\"accuracy\":%.2f,\"speed\":%.2f,\"heading\":%.2f,\"source\":\"%s\"}}",
      fix.latitude, fix.longitude, fix.accuracyMeters,
      fix.speedMetersPerSecond, fix.headingDegrees, source);
  if (payloadLength < 0 || static_cast<size_t>(payloadLength) >= sizeof(payload)) {
    logging::error("GPS telemetrijski zapis je predugačak.");
    return false;
  }

  WiFiClient client;
  HTTPClient http;
  if (!beginDeviceRequest(http, client, "/api/device/telemetry")) {
    logging::error("Nije moguće pokrenuti slanje GPS telemetrije.");
    return false;
  }

  http.addHeader("Content-Type", "application/json");
  const int responseCode = http.POST(
      reinterpret_cast<uint8_t*>(payload), static_cast<size_t>(payloadLength));
  http.end();

  if (responseCode == HTTP_CODE_OK) {
    logging::info("GPS telemetrija je poslana lokalnom poslužitelju.");
    return true;
  }

  char errorMessage[96];
  if (responseCode == HTTP_CODE_UNAUTHORIZED) {
    snprintf(errorMessage, sizeof(errorMessage),
        "Poslužitelj je odbio GPS telemetriju; provjerite token i dodjelu uređaja.");
  } else {
    snprintf(errorMessage, sizeof(errorMessage),
        "Slanje GPS telemetrije nije uspjelo; HTTP rezultat: %d.", responseCode);
  }
  logging::warning(errorMessage);
  return false;
}

}
}
