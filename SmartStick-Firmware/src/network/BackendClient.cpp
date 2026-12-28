#include "BackendClient.h"

#include <ArduinoJson.h>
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
const char kDeviceActiveRoutePath[] = "/api/device/navigation/active";
const char kDeviceVoiceCommandPath[] = "/api/device/voice-command";
const size_t kDeviceTokenLength = 43;
const size_t kMaximumNavigationResponseBytes = 65536;
const size_t kMaximumVoiceResponseBytes = 8192;
const size_t kMaximumVoiceAudioBytes = 160044;
smartstick::navigation::RoutePoint routePointBuffer[
    smartstick::navigation::RouteManager::kMaxRoutePoints];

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

bool beginDeviceRequest(HTTPClient& http, WiFiClient& client, const char* path,
                        unsigned long timeoutMs = smartstick::config::kBackendTimeoutMs) {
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

  http.setTimeout(timeoutMs);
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

bool readJsonNumber(JsonVariantConst value, double& number) {
  if (!value.is<double>() && !value.is<long>() && !value.is<unsigned long>()) {
    return false;
  }
  number = value.as<double>();
  return std::isfinite(number);
}

bool readRoutePoint(JsonVariantConst value, smartstick::navigation::RoutePoint& point) {
  if (!value.is<JsonObjectConst>()) {
    return false;
  }
  const JsonObjectConst object = value.as<JsonObjectConst>();
  if (object.size() != 2 ||
      !readJsonNumber(object["latitude"], point.latitude) ||
      !readJsonNumber(object["longitude"], point.longitude)) {
    return false;
  }
  return point.latitude >= -90.0 && point.latitude <= 90.0 &&
      point.longitude >= -180.0 && point.longitude <= 180.0;
}

bool hasSessionField(JsonObjectConst response) {
  for (const JsonPairConst field : response) {
    if (strcmp(field.key().c_str(), "session") == 0) {
      return true;
    }
  }
  return false;
}

void clearRoutePointBuffer() {
  for (size_t index = 0;
       index < smartstick::navigation::RouteManager::kMaxRoutePoints; ++index) {
    routePointBuffer[index] = {0.0, 0.0};
  }
}

bool validDeviceRoute(JsonVariantConst session, size_t& pointCount) {
  if (!session.is<JsonObjectConst>()) {
    return false;
  }
  const char* status = session["status"] | "";
  const char* sessionId = session["id"] | "";
  const char* destinationLabel = session["destination"]["label"] | "";
  const JsonVariantConst route = session["route"];
  if (strcmp(status, "planned") != 0 || strlen(sessionId) != 24 ||
      destinationLabel[0] == '\0' ||
      !route.is<JsonObjectConst>()) {
    return false;
  }

  const char* calculatedAt = route["calculatedAt"] | "";
  double distanceMeters = 0.0;
  double durationSeconds = 0.0;
  if (strlen(calculatedAt) < 20 ||
      !readJsonNumber(route["distanceMeters"], distanceMeters) ||
      distanceMeters < 0.0 || distanceMeters > 100000000.0 ||
      !readJsonNumber(route["durationSeconds"], durationSeconds) ||
      durationSeconds < 0.0 || durationSeconds > 31536000.0) {
    return false;
  }

  const JsonArrayConst points = route["points"].as<JsonArrayConst>();
  pointCount = points.size();
  if (pointCount < 2 || pointCount > smartstick::navigation::RouteManager::kMaxRoutePoints) {
    return false;
  }

  size_t index = 0;
  for (const JsonVariantConst point : points) {
    if (!readRoutePoint(point, routePointBuffer[index])) {
      return false;
    }
    ++index;
  }

  smartstick::navigation::RoutePoint ignoredPoint = {};
  return readRoutePoint(session["origin"]["point"], ignoredPoint) &&
      readRoutePoint(session["destination"]["point"], ignoredPoint);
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

bool BackendClient::fetchActiveRoute(navigation::RouteManager& routeManager) {
  if (!configured_ || !networkManager_.isConnected()) {
    return false;
  }

  WiFiClient client;
  HTTPClient http;
  if (!beginDeviceRequest(http, client, kDeviceActiveRoutePath)) {
    logging::error("Nije moguće pokrenuti dohvat aktivne navigacijske rute.");
    return false;
  }

  const int responseCode = http.GET();
  if (responseCode != HTTP_CODE_OK) {
    http.end();
    char errorMessage[96];
    snprintf(errorMessage, sizeof(errorMessage),
        "Dohvat aktivne rute nije uspio; HTTP rezultat: %d.", responseCode);
    logging::warning(errorMessage);
    return false;
  }

  const int responseLength = http.getSize();
  if (responseLength < 0 ||
      static_cast<size_t>(responseLength) > kMaximumNavigationResponseBytes) {
    http.end();
    logging::error("Odgovor aktivne rute nema valjanu ili sigurnu duljinu.");
    return false;
  }

  JsonDocument document;
  const DeserializationError parseError = deserializeJson(document, http.getStream());
  http.end();
  if (parseError || !document.is<JsonObjectConst>()) {
    logging::error("Odgovor aktivne rute nije valjan JSON zapis.");
    return false;
  }

  const JsonObjectConst response = document.as<JsonObjectConst>();
  if (!hasSessionField(response)) {
    logging::error("Odgovoru aktivne rute nedostaje navigacijska sesija.");
    return false;
  }

  const JsonVariantConst session = response["session"];
  if (session.isNull()) {
    clearRoutePointBuffer();
    const bool routeWasActive = routeManager.hasActiveRoute();
    routeManager.clear();
    if (routeWasActive) {
      logging::info("Backend nema aktivnu navigacijsku rutu; lokalni RAM zapis je obrisan.");
    }
    return true;
  }

  size_t pointCount = 0;
  const char* sessionId = session["id"] | "";
  if (!validDeviceRoute(session, pointCount)) {
    clearRoutePointBuffer();
    logging::error("Aktivna ruta ili njezina navigacijska sesija nisu valjane.");
    return false;
  }

  const bool routeSaved = routeManager.setActiveRoute(
      sessionId, routePointBuffer, pointCount);
  clearRoutePointBuffer();
  if (!routeSaved) {
    logging::error("Aktivna ruta ili njezina navigacijska sesija nisu valjane.");
    return false;
  }

  logging::info("Aktivna navigacijska ruta privremeno je učitana u RAM.");
  return true;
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

bool BackendClient::sendVoiceCommand(const uint8_t* audio, size_t audioLength) {
  if (!configured_ || !networkManager_.isConnected()) {
    logging::warning("Glasovna naredba nije poslana jer poslužitelj nije dostupan.");
    return false;
  }
  if (audio == nullptr || audioLength < 44 || audioLength > kMaximumVoiceAudioBytes) {
    logging::error("Zvučni zapis mikrofona nije valjan ili je prevelik.");
    return false;
  }

  WiFiClient client;
  HTTPClient http;
  if (!beginDeviceRequest(http, client, kDeviceVoiceCommandPath,
                          config::kVoiceCommandTimeoutMs)) {
    logging::error("Nije moguće pokrenuti slanje glasovne naredbe.");
    return false;
  }
  http.addHeader("Content-Type", "audio/wav");
  const int responseCode = http.POST(
      const_cast<uint8_t*>(audio), audioLength);
  if (responseCode != HTTP_CODE_CREATED) {
    http.end();
    char errorMessage[112];
    if (responseCode == 422) {
      snprintf(errorMessage, sizeof(errorMessage),
          "Backend nije prepoznao naredbu za odredište; HTTP rezultat: %d.", responseCode);
    } else if (responseCode == 409) {
      snprintf(errorMessage, sizeof(errorMessage),
          "Odredište nije jednoznačno ili lokacija nije svježa; HTTP rezultat: %d.",
          responseCode);
    } else if (responseCode == HTTP_CODE_SERVICE_UNAVAILABLE) {
      snprintf(errorMessage, sizeof(errorMessage),
          "Prepoznavanje govora nije dostupno; HTTP rezultat: %d.", responseCode);
    } else {
      snprintf(errorMessage, sizeof(errorMessage),
          "Glasovna naredba nije obrađena; HTTP rezultat: %d.", responseCode);
    }
    logging::warning(errorMessage);
    return false;
  }

  const int responseLength = http.getSize();
  if (responseLength < 0 ||
      static_cast<size_t>(responseLength) > kMaximumVoiceResponseBytes) {
    http.end();
    logging::error("Odgovor glasovne naredbe nema valjanu ili sigurnu duljinu.");
    return false;
  }

  JsonDocument document;
  const DeserializationError parseError = deserializeJson(document, http.getStream());
  http.end();
  if (parseError || !document.is<JsonObjectConst>()) {
    logging::error("Odgovor glasovne naredbe nije valjan JSON zapis.");
    return false;
  }

  const char* transcript = document["transcript"] | "";
  const char* destinationLabel = document["destination"]["label"] | "";
  const char* sessionId = document["session"]["id"] | "";
  const char* sessionStatus = document["session"]["status"] | "";
  if (transcript[0] == '\0' || destinationLabel[0] == '\0' ||
      strlen(sessionId) != 24 || strcmp(sessionStatus, "planned") != 0) {
    logging::error("Odgovoru glasovne naredbe nedostaju valjani podaci rute.");
    return false;
  }

  logging::info("Backend je prepoznao glasovnu naredbu i pokrenuo navigacijsku rutu.");
  return true;
}

}
}
