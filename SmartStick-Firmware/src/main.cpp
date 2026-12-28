#include <Arduino.h>

#include "config.h"
#include "utils/Logger.h"

void setup() {
  Serial.begin(smartstick::config::kSerialBaudRate);
  smartstick::logging::setMinimumLevel(smartstick::logging::LogLevel::Info);

  smartstick::logging::info("SMARTSTICK DEVICE STARTING");
  smartstick::logging::info("Ciljna pločica: ESP32-WROOM-32");
  smartstick::logging::info("Verzija firmwarea: " SMARTSTICK_FIRMWARE_VERSION);
  smartstick::logging::info("Faza 1: osnovni firmware i dijagnostika.");
  smartstick::logging::info("Device ID i serijski broj: nisu generirani (Faza 2).");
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
    smartstick::logging::info("STATUS: osnovni firmware radi; dodatni moduli nisu aktivirani.");
  }
}
