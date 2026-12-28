#include <Arduino.h>
#include <stdio.h>

#include "config.h"
#include "identity/DeviceIdentity.h"
#include "network/BackendClient.h"
#include "network/NetworkManager.h"
#include "utils/Logger.h"

namespace {

smartstick::identity::DeviceIdentity deviceIdentity;
smartstick::network::NetworkManager networkManager;
smartstick::network::BackendClient backendClient(networkManager);
bool identityReady = false;
bool networkConfigured = false;
bool backendConfigured = false;
bool backendConnected = false;

}

void setup() {
  Serial.begin(smartstick::config::kSerialBaudRate);
  smartstick::logging::setMinimumLevel(smartstick::logging::LogLevel::Info);

  smartstick::logging::info("POKRETANJE SMARTSTICK UREĐAJA");
  smartstick::logging::info("Ciljna pločica: ESP32-WROOM-32");
  smartstick::logging::info("Verzija firmwarea: " SMARTSTICK_FIRMWARE_VERSION);
  smartstick::logging::info("Faza 3: pokretanje mrežne komunikacije.");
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
  smartstick::logging::info("GPS: nije aktivan; modul nije pretpostavljen kao spojen.");
  smartstick::logging::info("Mikrofon i vibro motori: nisu aktivni.");
  smartstick::logging::info("GPIO pinovi ostaju neodabrani do potvrde stvarnog ožičenja.");
}

void loop() {
  static unsigned long lastStatusAt = 0;
  static unsigned long lastBackendCheckAt = 0;
  static bool backendCheckAttempted = false;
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
