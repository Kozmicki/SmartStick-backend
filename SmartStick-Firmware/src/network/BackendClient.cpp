#include "BackendClient.h"

#include "cJSON.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"

#include <climits>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <memory>

#include "config.h"
#include "network/DeviceConfiguration.h"
#include "network/PrivateIpv4.h"
#include "network/SosResponse.h"
#include "utils/Logger.h"

namespace {

const char kDeviceStatusPath[] = "/api/device/status";
const char kDeviceConfigPath[] = "/api/device/config";
const char kDeviceActiveRoutePath[] = "/api/device/navigation/active";
const char kDeviceVoiceCommandPath[] = "/api/device/voice-command";
const size_t kDeviceTokenLength = 43;
const size_t kMaximumNavigationResponseBytes = 65536;
const size_t kMaximumVoiceResponseBytes = 8192;
const size_t kMaximumVoiceAudioBytes = 160044;
smartstick::navigation::RoutePoint routePointBuffer[
    smartstick::navigation::RouteManager::kMaxRoutePoints];

bool isValidDeviceToken(const char* token) {
  if (token == nullptr || std::strlen(token) != kDeviceTokenLength) {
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

bool performDeviceRequest(const char* path, esp_http_client_method_t method,
                          const char* contentType, const uint8_t* payload,
                          size_t payloadLength, uint32_t timeoutMs,
                          char* response, size_t responseCapacity,
                          size_t& responseLength, int& responseCode) {
  responseLength = 0;
  responseCode = 0;
  if (path == nullptr || response == nullptr || responseCapacity < 2 ||
      payloadLength > INT_MAX || (payloadLength > 0 && payload == nullptr)) {
    return false;
  }
  response[0] = '\0';

  char url[128];
  const int urlLength = std::snprintf(
      url, sizeof(url), "http://%s:%u%s", smartstick::config::kBackendHost,
      smartstick::config::kBackendPort, path);
  if (urlLength < 0 || static_cast<size_t>(urlLength) >= sizeof(url)) {
    return false;
  }

  char authorization[sizeof("Bearer ") + kDeviceTokenLength];
  const int authorizationLength = std::snprintf(
      authorization, sizeof(authorization), "Bearer %s",
      smartstick::config::kDeviceToken);
  if (authorizationLength < 0 ||
      static_cast<size_t>(authorizationLength) >= sizeof(authorization)) {
    return false;
  }

  esp_http_client_config_t httpConfig = {};
  httpConfig.url = url;
  httpConfig.timeout_ms = static_cast<int>(timeoutMs);
  httpConfig.buffer_size = 4096;
  httpConfig.buffer_size_tx = 1024;
  httpConfig.disable_auto_redirect = true;
  esp_http_client_handle_t client = esp_http_client_init(&httpConfig);
  if (client == nullptr) {
    return false;
  }

  bool succeeded = esp_http_client_set_method(client, method) == ESP_OK &&
      esp_http_client_set_header(client, "Authorization", authorization) == ESP_OK &&
      esp_http_client_set_header(client, "Accept", "application/json") == ESP_OK;
  if (succeeded && contentType != nullptr) {
    succeeded =
        esp_http_client_set_header(client, "Content-Type", contentType) == ESP_OK;
  }
  if (succeeded) {
    succeeded = esp_http_client_open(
        client, static_cast<int>(payloadLength)) == ESP_OK;
  }

  size_t written = 0;
  while (succeeded && written < payloadLength) {
    const int result = esp_http_client_write(
        client, reinterpret_cast<const char*>(payload + written),
        static_cast<int>(payloadLength - written));
    if (result <= 0) {
      succeeded = false;
      break;
    }
    written += static_cast<size_t>(result);
  }

  if (succeeded) {
    const int64_t contentLength = esp_http_client_fetch_headers(client);
    succeeded = contentLength >= 0;
    responseCode = esp_http_client_get_status_code(client);
    while (succeeded && responseLength < responseCapacity - 1) {
      const int readLength = esp_http_client_read(
          client, response + responseLength,
          static_cast<int>(responseCapacity - responseLength - 1));
      if (readLength < 0) {
        succeeded = false;
        break;
      }
      if (readLength == 0) {
        break;
      }
      responseLength += static_cast<size_t>(readLength);
    }
    response[responseLength] = '\0';

    if (succeeded && responseLength == responseCapacity - 1) {
      char extraByte = '\0';
      succeeded = esp_http_client_read(client, &extraByte, 1) == 0;
    }
  }

  esp_http_client_close(client);
  esp_http_client_cleanup(client);
  return succeeded;
}

bool readJsonNumber(const cJSON* value, double& number) {
  if (!cJSON_IsNumber(value)) {
    return false;
  }
  number = value->valuedouble;
  return std::isfinite(number);
}

const cJSON* getItem(const cJSON* object, const char* name) {
  return cJSON_IsObject(object) ? cJSON_GetObjectItemCaseSensitive(object, name)
                                : nullptr;
}

const char* getString(const cJSON* object, const char* name) {
  const cJSON* value = getItem(object, name);
  return cJSON_IsString(value) && value->valuestring != nullptr
      ? value->valuestring
      : "";
}

bool readRoutePoint(const cJSON* value,
                    smartstick::navigation::RoutePoint& point) {
  if (!cJSON_IsObject(value) || cJSON_GetArraySize(value) != 2) {
    return false;
  }
  const cJSON* latitude = getItem(value, "latitude");
  const cJSON* longitude = getItem(value, "longitude");
  if (!readJsonNumber(latitude, point.latitude) ||
      !readJsonNumber(longitude, point.longitude)) {
    return false;
  }
  return point.latitude >= -90.0 && point.latitude <= 90.0 &&
      point.longitude >= -180.0 && point.longitude <= 180.0;
}

bool hasSessionField(const cJSON* response) {
  return getItem(response, "session") != nullptr;
}

void clearRoutePointBuffer() {
  for (size_t index = 0;
       index < smartstick::navigation::RouteManager::kMaxRoutePoints; ++index) {
    routePointBuffer[index] = {0.0, 0.0};
  }
}

bool validDeviceRoute(const cJSON* session, size_t& pointCount,
                      size_t& pageOffset, size_t& totalPoints) {
  if (!cJSON_IsObject(session)) {
    return false;
  }

  const char* status = getString(session, "status");
  const char* sessionId = getString(session, "id");
  const char* destinationLabel =
      getString(getItem(session, "destination"), "label");
  const cJSON* route = getItem(session, "route");
  if (std::strcmp(status, "planned") != 0 || std::strlen(sessionId) != 24 ||
      destinationLabel[0] == '\0' || !cJSON_IsObject(route)) {
    return false;
  }

  const char* calculatedAt = getString(route, "calculatedAt");
  double distanceMeters = 0.0;
  double durationSeconds = 0.0;
  if (std::strlen(calculatedAt) < 20 ||
      !readJsonNumber(getItem(route, "distanceMeters"), distanceMeters) ||
      distanceMeters < 0.0 || distanceMeters > 100000000.0 ||
      !readJsonNumber(getItem(route, "durationSeconds"), durationSeconds) ||
      durationSeconds < 0.0 || durationSeconds > 31536000.0) {
    return false;
  }

  const cJSON* points = getItem(route, "points");
  if (!cJSON_IsArray(points)) {
    return false;
  }
  pointCount = static_cast<size_t>(cJSON_GetArraySize(points));
  if (pointCount < 2 ||
      pointCount > smartstick::navigation::RouteManager::kMaxRoutePoints) {
    return false;
  }

  size_t index = 0;
  const cJSON* point = nullptr;
  cJSON_ArrayForEach(point, points) {
    if (!readRoutePoint(point, routePointBuffer[index])) {
      return false;
    }
    ++index;
  }

  const cJSON* page = getItem(session, "page");
  double offset = 0.0;
  double total = 0.0;
  if (!readJsonNumber(getItem(page, "offset"), offset) ||
      !readJsonNumber(getItem(page, "totalPoints"), total) ||
      offset < 0 || total < 2 || total > 25000 ||
      std::floor(offset) != offset || std::floor(total) != total ||
      offset >= total - 1) return false;
  pageOffset = static_cast<size_t>(offset);
  totalPoints = static_cast<size_t>(total);
  if (pointCount != (totalPoints - pageOffset < smartstick::navigation::RouteManager::kMaxRoutePoints
          ? totalPoints - pageOffset
          : static_cast<size_t>(smartstick::navigation::RouteManager::kMaxRoutePoints))) return false;
  const cJSON* nextOffset = getItem(page, "nextOffset");
  if (pageOffset + pointCount < totalPoints) {
    double next = 0.0;
    if (!readJsonNumber(nextOffset, next) ||
        next != static_cast<double>(pageOffset + pointCount - 1)) return false;
  } else if (!cJSON_IsNull(nextOffset)) {
    return false;
  }

  smartstick::navigation::RoutePoint ignoredPoint = {};
  return readRoutePoint(
             getItem(getItem(session, "origin"), "point"), ignoredPoint) &&
      readRoutePoint(
             getItem(getItem(session, "destination"), "point"), ignoredPoint);
}

}

namespace smartstick {
namespace network {

BackendClient::BackendClient(const NetworkManager& networkManager)
    : networkManager_(networkManager), configured_(false) {}

bool BackendClient::begin() {
  if (!isPrivateIpv4Address(config::kBackendHost) ||
      config::kBackendPort == 0 || config::kBackendPort > 65535) {
    logging::error(
        "Lokalni poslužitelj mora imati valjanu privatnu IPv4 adresu i port.");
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

bool BackendClient::checkConnection(char* assignedPersonId, char* assignmentId) {
  if (assignedPersonId == nullptr || assignmentId == nullptr) {
    logging::error("Nije moguće pohraniti dodjelu uređaja.");
    return false;
  }
  assignedPersonId[0] = '\0';
  assignmentId[0] = '\0';
  if (!configured_ || !networkManager_.isConnected()) {
    return false;
  }

  char response[1024];
  size_t responseLength = 0;
  int responseCode = 0;
  if (!performDeviceRequest(
          kDeviceStatusPath, HTTP_METHOD_GET, nullptr, nullptr, 0,
          config::kBackendTimeoutMs, response, sizeof(response),
          responseLength, responseCode)) {
    logging::error("HTTP provjera lokalnog poslužitelja nije uspjela.");
    return false;
  }
  if (responseCode == 200) {
    if (!parseAssignedPerson(response, responseLength, assignedPersonId, assignmentId)) {
      logging::warning("Dodjela uređaja nije potvrđena; SOS bez pouzdane dodjele ostaje u redu.");
    }
    logging::info(
        "Veza s lokalnim poslužiteljem i autentifikacija uređaja su potvrđene.");
    return true;
  }

  char errorMessage[112];
  if (responseCode == 401) {
    std::snprintf(errorMessage, sizeof(errorMessage),
        "Poslužitelj je odbio uređaj; provjerite token, aktivnost i dodjelu uređaja.");
  } else {
    std::snprintf(errorMessage, sizeof(errorMessage),
        "Provjera lokalnog poslužitelja nije uspjela; HTTP rezultat: %d.",
        responseCode);
  }
  logging::warning(errorMessage);
  return false;
}

bool BackendClient::fetchSensorInterval(uint32_t& intervalMs) {
  if (!configured_ || !networkManager_.isConnected()) {
    logging::warning("Konfiguraciju senzora nije moguće dohvatiti bez mrežne veze.");
    return false;
  }
  char response[1024];
  size_t responseLength = 0;
  int responseCode = 0;
  if (!performDeviceRequest(
          kDeviceConfigPath, HTTP_METHOD_GET, nullptr, nullptr, 0,
          config::kBackendTimeoutMs, response, sizeof(response),
          responseLength, responseCode)) {
    logging::warning("Dohvat konfiguracije senzora nije uspio.");
    return false;
  }
  if (responseCode != 200) {
    char message[96];
    std::snprintf(message, sizeof(message),
                  "Konfiguracija senzora nije dohvaćena; HTTP rezultat: %d.", responseCode);
    logging::warning(message);
    return false;
  }
  if (!parseSensorInterval(response, responseLength, intervalMs)) {
    logging::warning("Konfiguracija senzora nije valjana.");
    return false;
  }
  return true;
}

bool BackendClient::fetchActiveRoute(navigation::RouteManager& routeManager, bool nextPage) {
  if (!configured_ || !networkManager_.isConnected()) {
    return false;
  }

  if (nextPage && !routeManager.hasNextPage()) {
    logging::error("Sljedeći dio rute ne postoji.");
    return false;
  }
  const size_t requestedOffset = routeManager.hasActiveRoute()
      ? routeManager.pageOffset() + (nextPage ? routeManager.pointCount() - 1 : 0)
      : 0;
  char path[128];
  const int pathLength = routeManager.hasActiveRoute()
      ? std::snprintf(path, sizeof(path), "%s?offset=%u&sessionId=%s",
                      kDeviceActiveRoutePath, static_cast<unsigned int>(requestedOffset),
                      routeManager.sessionId())
      : std::snprintf(path, sizeof(path), "%s?offset=0", kDeviceActiveRoutePath);
  if (pathLength < 0 || static_cast<size_t>(pathLength) >= sizeof(path)) {
    logging::error("Zahtjev za dio navigacijske rute je predugačak.");
    return false;
  }
  const size_t responseCapacity = kMaximumNavigationResponseBytes + 1;
  std::unique_ptr<char, decltype(&std::free)> response(
      static_cast<char*>(std::malloc(responseCapacity)), &std::free);
  if (!response) {
    logging::error("Nije moguće alocirati memoriju za odgovor navigacijske rute.");
    return false;
  }
  size_t responseLength = 0;
  int responseCode = 0;
  if (!performDeviceRequest(
          path, HTTP_METHOD_GET, nullptr, nullptr, 0,
          config::kBackendTimeoutMs, response.get(), responseCapacity,
          responseLength, responseCode)) {
    logging::error("Nije moguće pročitati odgovor aktivne navigacijske rute.");
    return false;
  }
  if (responseCode == 409 && routeManager.hasActiveRoute()) {
    routeManager.clear();
    logging::warning("Aktivna ruta je promijenjena; ponovno je dohvaćam od početka.");
    response.reset();
    return fetchActiveRoute(routeManager);
  }
  if (responseCode != 200) {
    char errorMessage[96];
    std::snprintf(errorMessage, sizeof(errorMessage),
        "Dohvat aktivne rute nije uspio; HTTP rezultat: %d.", responseCode);
    logging::warning(errorMessage);
    return false;
  }

  char* resizedResponse = static_cast<char*>(
      std::realloc(response.get(), responseLength + 1));
  if (resizedResponse == nullptr) {
    logging::error("Nije moguće prilagoditi memoriju za odgovor navigacijske rute.");
    return false;
  }
  response.release();
  response.reset(resizedResponse);
  cJSON* document = cJSON_ParseWithLength(response.get(), responseLength);
  if (!cJSON_IsObject(document)) {
    cJSON_Delete(document);
    char errorMessage[192];
    std::snprintf(errorMessage, sizeof(errorMessage),
        "Odgovor aktivne rute nije valjan JSON zapis; primljeno %u B, slobodno %u B, najveći blok %u B.",
        static_cast<unsigned int>(responseLength),
        static_cast<unsigned int>(heap_caps_get_free_size(MALLOC_CAP_8BIT)),
        static_cast<unsigned int>(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT)));
    logging::error(errorMessage);
    return false;
  }

  if (!hasSessionField(document)) {
    cJSON_Delete(document);
    logging::error("Odgovoru aktivne rute nedostaje navigacijska sesija.");
    return false;
  }

  const cJSON* session = getItem(document, "session");
  if (cJSON_IsNull(session)) {
    cJSON_Delete(document);
    clearRoutePointBuffer();
    const bool routeWasActive = routeManager.hasActiveRoute();
    routeManager.clear();
    if (routeWasActive) {
      logging::info(
          "Backend nema aktivnu navigacijsku rutu; lokalni RAM zapis je obrisan.");
    }
    return true;
  }

  size_t pointCount = 0;
  size_t pageOffset = 0;
  size_t totalPoints = 0;
  const char* sessionId = getString(session, "id");
  if (!validDeviceRoute(session, pointCount, pageOffset, totalPoints) ||
      pageOffset != requestedOffset ||
      (routeManager.hasActiveRoute() && std::strcmp(sessionId, routeManager.sessionId()) != 0)) {
    cJSON_Delete(document);
    clearRoutePointBuffer();
    routeManager.clear();
    logging::error("Aktivna ruta ili njezina navigacijska sesija nisu valjane.");
    return false;
  }

  const bool routeSaved = routeManager.setRoutePage(
      sessionId, routePointBuffer, pointCount, pageOffset, totalPoints);
  cJSON_Delete(document);
  clearRoutePointBuffer();
  if (!routeSaved) {
    routeManager.clear();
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

  const bool validSource = fix.source == gps::GpsFixSource::Device ||
      fix.source == gps::GpsFixSource::Simulation;
  if (!validSource || !std::isfinite(fix.latitude) || fix.latitude < -90.0 ||
      fix.latitude > 90.0 || !std::isfinite(fix.longitude) ||
      fix.longitude < -180.0 || fix.longitude > 180.0 ||
      !std::isfinite(fix.accuracyMeters) || fix.accuracyMeters < 0.0 ||
      fix.accuracyMeters > 100000.0 ||
      !std::isfinite(fix.speedMetersPerSecond) ||
      fix.speedMetersPerSecond < 0.0 ||
      fix.speedMetersPerSecond > 100000.0 ||
      !std::isfinite(fix.headingDegrees) || fix.headingDegrees < 0.0 ||
      fix.headingDegrees > 360.0) {
    logging::error("GPS točka nije valjana; telemetrija nije poslana.");
    return false;
  }

  const char* source = fix.source == gps::GpsFixSource::Simulation
      ? "simulation"
      : "device";
  char routeMetadata[96] = {};
  if (fix.source == gps::GpsFixSource::Simulation && fix.simulationRouteId[0] != '\0') {
    if (strnlen(fix.simulationRouteId, sizeof(fix.simulationRouteId)) != 24) {
      logging::error("Identifikator simulirane rute nije valjan.");
      return false;
    }
    for (size_t index = 0; index < 24; ++index) {
      const char digit = fix.simulationRouteId[index];
      if (!((digit >= '0' && digit <= '9') || (digit >= 'a' && digit <= 'f') ||
            (digit >= 'A' && digit <= 'F'))) {
        logging::error("Identifikator simulirane rute nije valjan.");
        return false;
      }
    }
    std::snprintf(routeMetadata, sizeof(routeMetadata),
                  ",\"simulationRouteId\":\"%s\",\"simulationRouteComplete\":%s",
                  fix.simulationRouteId, fix.simulationRouteComplete ? "true" : "false");
  }
  char payload[320];
  const int payloadLength = std::snprintf(
      payload, sizeof(payload),
      "{\"location\":{\"latitude\":%.7f,\"longitude\":%.7f,"
      "\"accuracy\":%.2f,\"speed\":%.2f,\"heading\":%.2f,\"source\":\"%s\"%s}}",
      fix.latitude, fix.longitude, fix.accuracyMeters,
      fix.speedMetersPerSecond, fix.headingDegrees, source, routeMetadata);
  if (payloadLength < 0 ||
      static_cast<size_t>(payloadLength) >= sizeof(payload)) {
    logging::error("GPS telemetrijski zapis je predugačak.");
    return false;
  }

  char response[1024];
  size_t responseLength = 0;
  int responseCode = 0;
  if (!performDeviceRequest(
          "/api/device/telemetry", HTTP_METHOD_POST, "application/json",
          reinterpret_cast<const uint8_t*>(payload),
          static_cast<size_t>(payloadLength), config::kBackendTimeoutMs,
          response, sizeof(response), responseLength, responseCode)) {
    logging::error("Slanje GPS telemetrije nije uspjelo.");
    return false;
  }
  if (responseCode == 200) {
    logging::info("GPS telemetrija je poslana lokalnom poslužitelju.");
    return true;
  }

  char errorMessage[112];
  if (responseCode == 401) {
    std::snprintf(errorMessage, sizeof(errorMessage),
        "Poslužitelj je odbio GPS telemetriju; provjerite token i dodjelu uređaja.");
  } else {
    std::snprintf(errorMessage, sizeof(errorMessage),
        "Slanje GPS telemetrije nije uspjelo; HTTP rezultat: %d.", responseCode);
  }
  logging::warning(errorMessage);
  return false;
}

telemetry::SosDelivery BackendClient::sendSos(
    const char* eventId, const char* personId, const char* assignmentId) {
  if (!configured_ || !networkManager_.isConnected()) {
    logging::warning("SOS događaj nije poslan jer veza nije dostupna.");
    return telemetry::SosDelivery::Failed;
  }
  if (!telemetry::validSosPersonId(personId) || !telemetry::validSosPersonId(assignmentId) ||
      eventId == nullptr || std::strlen(eventId) != 20 ||
      std::strncmp(eventId, "sos-", 4) != 0) {
    logging::error("Identifikator SOS događaja nije valjan.");
    return telemetry::SosDelivery::Failed;
  }
  for (size_t index = 4; index < 20; ++index) {
    const char digit = eventId[index];
    if (!((digit >= '0' && digit <= '9') || (digit >= 'a' && digit <= 'f'))) {
      logging::error("Identifikator SOS događaja nije valjan.");
      return telemetry::SosDelivery::Failed;
    }
  }

  char payload[160];
  const int payloadLength = std::snprintf(
      payload, sizeof(payload),
      "{\"alerts\":[{\"type\":\"sos\",\"eventId\":\"%s\",\"personId\":\"%s\",\"assignmentId\":\"%s\"}]}",
      eventId, personId, assignmentId);
  if (payloadLength < 0 || static_cast<size_t>(payloadLength) >= sizeof(payload)) {
    logging::error("SOS zahtjev je predugačak.");
    return telemetry::SosDelivery::Failed;
  }
  char response[1024];
  size_t responseLength = 0;
  int responseCode = 0;
  if (!performDeviceRequest(
          "/api/device/telemetry", HTTP_METHOD_POST, "application/json",
          reinterpret_cast<const uint8_t*>(payload), static_cast<size_t>(payloadLength),
          config::kBackendTimeoutMs, response, sizeof(response), responseLength, responseCode)) {
    logging::warning("Slanje SOS događaja nije uspjelo; ostaje u redu.");
    return telemetry::SosDelivery::Failed;
  }
  if (responseCode != 200) {
    if (responseCode == 409) {
      cJSON* document = cJSON_ParseWithLength(response, responseLength);
      const char* code = getString(document, "code");
      const bool changed = code != nullptr && std::strcmp(code, "SOS_ASSIGNMENT_CHANGED") == 0;
      cJSON_Delete(document);
      if (changed) {
        logging::warning("Poslužitelj nije potvrdio SOS dodjelu; događaj ostaje u redu.");
        return telemetry::SosDelivery::AssignmentMismatch;
      }
    }
    char message[96];
    std::snprintf(message, sizeof(message),
                  "SOS događaj nije prihvaćen; HTTP rezultat: %d.", responseCode);
    logging::warning(message);
    return telemetry::SosDelivery::Failed;
  }
  const SosResponse result = parseSosResponse(response, responseLength);
  if (result == SosResponse::NoRecipients) {
    logging::warning("SOS nije spremljen skrbniku; događaj ostaje u redu.");
    return telemetry::SosDelivery::NoRecipients;
  }
  if (result != SosResponse::Stored) {
    logging::warning("Nema potvrde da je SOS obavijest spremljena skrbniku; događaj ostaje u redu.");
    return telemetry::SosDelivery::Failed;
  }
  logging::info("SOS obavijest je spremljena skrbniku; primitak nije potvrđen.");
  return telemetry::SosDelivery::Stored;
}

bool BackendClient::sendSimulatedSensors(bool gpsSimulationStarted) {
  if (!configured_ || !networkManager_.isConnected()) {
    return false;
  }

  char payload[512];
  const int payloadLength = std::snprintf(
      payload, sizeof(payload),
      "{\"batteryLevel\":80,\"batterySource\":\"simulation\","
      "\"firmwareVersion\":\"" SMARTSTICK_FIRMWARE_VERSION "\","
      "\"sensors\":["
      "{\"type\":\"gps_status\",\"value\":%d,\"source\":\"simulation\"},"
      "{\"type\":\"battery_temperature\",\"value\":28.0,\"unit\":\"C\",\"source\":\"simulation\"},"
      "{\"type\":\"obstacle_status\",\"value\":0,\"source\":\"simulation\"}]}",
      gpsSimulationStarted ? 1 : 0);
  if (payloadLength < 0 || static_cast<size_t>(payloadLength) >= sizeof(payload)) {
    logging::error("Simulirani telemetrijski zapis je predugačak.");
    return false;
  }
  char response[1024];
  size_t responseLength = 0;
  int responseCode = 0;
  if (!performDeviceRequest(
          "/api/device/telemetry", HTTP_METHOD_POST, "application/json",
          reinterpret_cast<const uint8_t*>(payload),
          static_cast<size_t>(payloadLength),
          config::kBackendTimeoutMs, response, sizeof(response),
          responseLength, responseCode)) {
    logging::error("Slanje simulirane baterije i senzora nije uspjelo.");
    return false;
  }
  if (responseCode != 200) {
    char errorMessage[112];
    std::snprintf(errorMessage, sizeof(errorMessage),
        "Simulirana telemetrija nije prihvaćena; HTTP rezultat: %d.", responseCode);
    logging::warning(errorMessage);
    return false;
  }
  logging::info("Simulirani podaci GPS-a, baterije i prepreka su poslani.");
  return true;
}

bool BackendClient::sendVoiceCommand(const uint8_t* audio, size_t audioLength) {
  if (!configured_ || !networkManager_.isConnected()) {
    logging::warning(
        "Glasovna naredba nije poslana jer poslužitelj nije dostupan.");
    return false;
  }
  if (audio == nullptr || audioLength < 44 ||
      audioLength > kMaximumVoiceAudioBytes) {
    logging::error("Zvučni zapis mikrofona nije valjan ili je prevelik.");
    return false;
  }

  char response[kMaximumVoiceResponseBytes + 1];
  size_t responseLength = 0;
  int responseCode = 0;
  if (!performDeviceRequest(
          kDeviceVoiceCommandPath, HTTP_METHOD_POST, "audio/wav", audio,
          audioLength, config::kVoiceCommandTimeoutMs, response,
          sizeof(response), responseLength, responseCode)) {
    logging::error("Slanje glasovne naredbe nije uspjelo.");
    return false;
  }
  if (responseCode != 201) {
    char errorMessage[112];
    if (responseCode == 422) {
      std::snprintf(errorMessage, sizeof(errorMessage),
          "Backend nije prepoznao naredbu za odredište; HTTP rezultat: %d.",
          responseCode);
    } else if (responseCode == 409) {
      std::snprintf(errorMessage, sizeof(errorMessage),
          "Odredište nije jednoznačno ili lokacija nije svježa; HTTP rezultat: %d.",
          responseCode);
    } else if (responseCode == 503) {
      std::snprintf(errorMessage, sizeof(errorMessage),
          "Prepoznavanje govora nije dostupno; HTTP rezultat: %d.", responseCode);
    } else {
      std::snprintf(errorMessage, sizeof(errorMessage),
          "Glasovna naredba nije obrađena; HTTP rezultat: %d.", responseCode);
    }
    logging::warning(errorMessage);
    return false;
  }

  cJSON* document = cJSON_ParseWithLength(response, responseLength);
  if (!cJSON_IsObject(document)) {
    cJSON_Delete(document);
    logging::error("Odgovor glasovne naredbe nije valjan JSON zapis.");
    return false;
  }

  const char* transcript = getString(document, "transcript");
  const cJSON* destination = getItem(document, "destination");
  const char* destinationLabel = getString(destination, "label");
  const cJSON* session = getItem(document, "session");
  const char* sessionId = getString(session, "id");
  const char* sessionStatus = getString(session, "status");
  const bool validResponse = transcript[0] != '\0' &&
      destinationLabel[0] != '\0' && std::strlen(sessionId) == 24 &&
      std::strcmp(sessionStatus, "planned") == 0;
  cJSON_Delete(document);
  if (!validResponse) {
    logging::error(
        "Odgovoru glasovne naredbe nedostaju valjani podaci rute.");
    return false;
  }

  logging::info(
      "Backend je prepoznao glasovnu naredbu i pokrenuo navigacijsku rutu.");
  return true;
}

}
}
