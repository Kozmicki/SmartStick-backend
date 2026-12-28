#include <Arduino.h>
#include <stdio.h>

#include "config.h"
#include "gps/GpsFilter.h"
#include "gps/GPSManager.h"
#include "gps/GPSSimulator.h"
#include "identity/DeviceIdentity.h"
#include "navigation/DeviationDetector.h"
#include "navigation/RouteManager.h"
#include "network/BackendClient.h"
#include "network/NetworkManager.h"
#include "utils/Logger.h"

namespace {

smartstick::identity::DeviceIdentity deviceIdentity;
smartstick::gps::GPSSimulator gpsSimulator(
    smartstick::config::kGpsSimulationStartLatitude,
    smartstick::config::kGpsSimulationStartLongitude,
    smartstick::config::kGpsSimulationEndLatitude,
    smartstick::config::kGpsSimulationEndLongitude,
    smartstick::config::kGpsSimulationStepMeters,
    smartstick::config::kGpsSimulationIntervalMs,
    smartstick::config::kGpsSimulationAccuracyMeters);
smartstick::gps::GPSManager gpsManager(gpsSimulator);
smartstick::gps::GpsFilter gpsFilter(
    smartstick::config::kGpsFilterSmoothingFactor,
    smartstick::config::kGpsFilterMaximumAccuracyMeters);
smartstick::navigation::RouteManager routeManager;
smartstick::navigation::DeviationDetector deviationDetector(
    smartstick::config::kRouteDeviationDeadZoneMeters);
smartstick::network::NetworkManager networkManager;
smartstick::network::BackendClient backendClient(networkManager);
bool identityReady = false;
bool networkConfigured = false;
bool backendConfigured = false;
bool backendConnected = false;
bool gpsSimulationStartAttempted = false;
bool gpsSimulationStarted = false;
bool gpsSimulationCompletionLogged = false;

}

void setup() {
  Serial.begin(smartstick::config::kSerialBaudRate);
  smartstick::logging::setMinimumLevel(smartstick::logging::LogLevel::Info);

  smartstick::logging::info("POKRETANJE SMARTSTICK UREĐAJA");
  smartstick::logging::info("Ciljna pločica: ESP32-WROOM-32");
  smartstick::logging::info("Verzija firmwarea: " SMARTSTICK_FIRMWARE_VERSION);
  smartstick::logging::info("Faza 6: pokretanje navigacije i mrežne komunikacije.");
  identityReady = deviceIdentity.begin();
  if (identityReady) {
    char identityLine[64];
    snprintf(identityLine, sizeof(identityLine), "ID uređaja: %s", deviceIdentity.deviceId());
    smartstick::logging::info(identityLine);
    snprintf(identityLine, sizeof(identityLine), "Serijski broj: %s", deviceIdentity.serialNumber());
    smartstick::logging::info(identityLine);
  } else {
    smartstick::logging::error("Identitet nije moguće učitati ili trajno spremiti.");
  }
  networkConfigured = networkManager.begin();
  backendConfigured = backendClient.begin();
  smartstick::logging::info("Navigacija: upravitelj rute, GPS filtar i detektor odstupanja su spremni.");
  smartstick::logging::info("Mikrofon i vibro motori: nisu aktivni.");
  smartstick::logging::info("GPIO pinovi ostaju neodabrani do potvrde stvarnog ožičenja.");
}

void loop() {
  static unsigned long lastStatusAt = 0;
  static unsigned long lastBackendCheckAt = 0;
  static unsigned long lastRouteFetchAt = 0;
  static bool backendCheckAttempted = false;
  static bool routeFetchAttempted = false;
  static unsigned long lastDeviationLogAt = 0;
  static bool deviationWasReported = false;
  static smartstick::navigation::DeviationSide lastDeviationSide =
      smartstick::navigation::DeviationSide::OnRoute;
  const unsigned long now = millis();

  networkManager.loop();
  if (!networkManager.isConnected()) {
    backendConnected = false;
  }

  if (identityReady && backendConfigured && networkManager.isConnected() &&
      (!backendCheckAttempted ||
       now - lastBackendCheckAt >= smartstick::config::kBackendCheckIntervalMs)) {
    lastBackendCheckAt = now;
    backendCheckAttempted = true;
    backendConnected = backendClient.checkConnection();
  }

  if (backendConnected &&
      (!routeFetchAttempted ||
       now - lastRouteFetchAt >= smartstick::config::kNavigationRouteCheckIntervalMs)) {
    routeFetchAttempted = true;
    lastRouteFetchAt = now;
    backendClient.fetchActiveRoute(routeManager);
  }

  if (backendConnected && !gpsSimulationStartAttempted) {
    gpsSimulationStartAttempted = true;
    gpsSimulationStarted = gpsManager.begin();
    if (gpsSimulationStarted) {
      smartstick::logging::info("GPS simulacija Ploče–Vladimira Nazora 43 je pokrenuta.");
    } else {
      smartstick::logging::error("GPS simulaciju nije moguće pokrenuti.");
    }
  }

  if (backendConnected && gpsSimulationStarted) {
    smartstick::gps::GpsFix fix = {};
    if (gpsManager.poll(fix)) {
      smartstick::gps::GpsFix filteredFix = {};
      if (gpsFilter.update(fix, filteredFix) && routeManager.hasActiveRoute()) {
        smartstick::navigation::DeviationResult deviation = {};
        if (deviationDetector.evaluate(filteredFix, routeManager, deviation)) {
          if (deviation.outsideDeadZone) {
            const bool sideChanged = deviation.side != lastDeviationSide;
            if (!deviationWasReported || sideChanged ||
                now - lastDeviationLogAt >= smartstick::config::kStatusIntervalMs) {
              const char* side = deviation.side == smartstick::navigation::DeviationSide::Left
                  ? "lijevo"
                  : deviation.side == smartstick::navigation::DeviationSide::Right
                      ? "desno"
                      : "nepoznata strana";
              const char* source = fix.source == smartstick::gps::GpsFixSource::Simulation
                  ? "SIMULACIJA GPS"
                  : "GPS";
              char deviationLine[128];
              snprintf(deviationLine, sizeof(deviationLine),
                  "%s: odstupanje od aktivne rute %.1f m, %s.",
                  source, deviation.distanceMeters, side);
              smartstick::logging::warning(deviationLine);
              lastDeviationLogAt = now;
            }
            deviationWasReported = true;
            lastDeviationSide = deviation.side;
          } else if (deviationWasReported) {
            smartstick::logging::info("Lokacija se vratila unutar mrtve zone rute.");
            deviationWasReported = false;
            lastDeviationSide = smartstick::navigation::DeviationSide::OnRoute;
          }
        }
      } else if (!routeManager.hasActiveRoute()) {
        deviationWasReported = false;
        lastDeviationSide = smartstick::navigation::DeviationSide::OnRoute;
      }

      if (backendClient.sendLocation(fix)) {
        char locationLine[128];
        snprintf(locationLine, sizeof(locationLine),
            "SIMULACIJA GPS: %.7f, %.7f; brzina %.1f m/s.",
            fix.latitude, fix.longitude, fix.speedMetersPerSecond);
        smartstick::logging::info(locationLine);
        if (gpsManager.isFinished() && !gpsSimulationCompletionLogged) {
          gpsSimulationCompletionLogged = true;
          smartstick::logging::info("GPS simulacija je stigla do završne koordinate.");
        }
      } else {
        backendConnected = false;
      }
    }
  }

  if (now - lastStatusAt >= smartstick::config::kStatusIntervalMs) {
    lastStatusAt = now;
    if (!identityReady) {
      smartstick::logging::info("STANJE: identitet nije dostupan.");
    } else if (!networkConfigured) {
      smartstick::logging::info("STANJE: Wi-Fi vjerodajnice nisu konfigurirane.");
    } else if (!networkManager.isConnected()) {
      smartstick::logging::info("STANJE: čeka se Wi-Fi veza.");
    } else if (!backendConfigured) {
      smartstick::logging::info("STANJE: Wi-Fi radi; konfiguracija poslužitelja nije potpuna.");
    } else {
      smartstick::logging::info(backendConnected
          ? "STANJE: veza s lokalnim poslužiteljem je potvrđena."
          : "STANJE: Wi-Fi radi; čeka se potvrda lokalnog poslužitelja.");
    }
  }

  delay(10);
}
