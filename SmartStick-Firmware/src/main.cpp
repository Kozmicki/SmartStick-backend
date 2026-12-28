#include <Arduino.h>
#include <stdio.h>

#include "config.h"
#include "identity/DeviceIdentity.h"
#include "utils/Logger.h"

namespace {

smartstick::identity::DeviceIdentity deviceIdentity;
bool identityReady = false;

}

void setup() {
  Serial.begin(smartstick::config::kSerialBaudRate);
  smartstick::logging::setMinimumLevel(smartstick::logging::LogLevel::Info);

  smartstick::logging::info("POKRETANJE SMARTSTICK UREĐAJA");
  smartstick::logging::info("Ciljna pločica: ESP32-WROOM-32");
  smartstick::logging::info("Verzija firmwarea: " SMARTSTICK_FIRMWARE_VERSION);
  smartstick::logging::info("Faza 2: učitavanje identiteta uređaja iz NVS-a.");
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
  smartstick::logging::info("GPS: nije aktivan; modul nije pretpostavljen kao spojen.");
  smartstick::logging::info("Mreža: nije aktivna; backend nije povezan.");
  smartstick::logging::info("Mikrofon i vibro motori: nisu aktivni.");
  smartstick::logging::info("GPIO pinovi ostaju neodabrani do potvrde stvarnog ožičenja.");
}

void loop() {
  static unsigned long lastStatusAt = 0;
  const unsigned long now = millis();

  if (now - lastStatusAt >= smartstick::config::kStatusIntervalMs) {
    lastStatusAt = now;
    smartstick::logging::info(identityReady
        ? "STANJE: firmware radi; identitet je učitan."
        : "STANJE: identitet nije dostupan; mrežna komunikacija nije spremna.");
  }
}
