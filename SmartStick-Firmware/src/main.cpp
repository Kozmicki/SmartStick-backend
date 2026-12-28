#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <stdio.h>

#include "config.h"
#include "audio/MicrophoneManager.h"
#include "gps/GpsFilter.h"
#include "gps/GPSManager.h"
#include "gps/GPSSimulator.h"
#include "identity/DeviceIdentity.h"
#include "motors/MotorOutput.h"
#include "motors/VibrationManager.h"
#include "navigation/DeviationDetector.h"
#include "navigation/RouteManager.h"
#include "network/BackendClient.h"
#include "network/NetworkManager.h"
#include "pins.h"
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
smartstick::motors::SimulatedMotorOutput simulatedMotorOutput;
smartstick::motors::PwmMotorOutput pwmMotorOutput(
    smartstick::pins::kMotorLeft, smartstick::pins::kMotorRight);
smartstick::motors::MotorOutput& selectedMotorOutput =
    smartstick::config::kVibrationSimulationEnabled
        ? static_cast<smartstick::motors::MotorOutput&>(simulatedMotorOutput)
        : static_cast<smartstick::motors::MotorOutput&>(pwmMotorOutput);
smartstick::motors::VibrationManager vibrationManager(selectedMotorOutput);
smartstick::audio::MicrophoneManager microphoneManager;
smartstick::network::NetworkManager networkManager;
smartstick::network::BackendClient backendClient(networkManager);
bool identityReady = false;
bool vibrationReady = false;
bool microphoneReady = false;
bool networkConfigured = false;
bool backendConfigured = false;
bool backendConnected = false;
bool gpsSimulationStartAttempted = false;
bool gpsSimulationStarted = false;
bool gpsSimulationCompletionLogged = false;
bool voiceSimulationAttempted = false;
volatile bool voiceSimulationTaskRunning = false;

void microphoneSimulationTask(void*) {
  const uint8_t* audio = nullptr;
  size_t audioLength = 0;
  if (microphoneManager.capture(audio, audioLength)) {
    backendClient.sendVoiceCommand(audio, audioLength);
  } else {
    smartstick::logging::error("Simulirani zvučni zapis nije moguće izraditi.");
  }
  voiceSimulationTaskRunning = false;
  vTaskDelete(nullptr);
}

}

void setup() {
  Serial.begin(smartstick::config::kSerialBaudRate);
  smartstick::logging::setMinimumLevel(smartstick::logging::LogLevel::Info);

  smartstick::logging::info("POKRETANJE SMARTSTICK UREĐAJA");
  smartstick::logging::info("Ciljna pločica: ESP32-WROOM-32");
  smartstick::logging::info("Verzija firmwarea: " SMARTSTICK_FIRMWARE_VERSION);
  if (smartstick::config::kMicrophoneSimulationEnabled) {
    microphoneReady = microphoneManager.begin();
    if (microphoneReady) {
      smartstick::logging::info(
          "Simulacija mikrofona je spremna; generira se jednokratni testni WAV tišine.");
    }
  }
  smartstick::logging::info("Faza 7: pokretanje vibracijskog izlaza.");
  vibrationReady = vibrationManager.begin();
  if (!vibrationReady) {
    smartstick::logging::error(
        "Vibro izlaz nije spreman; navigacija će raditi bez vibracijskih upozorenja.");
  } else {
    smartstick::logging::info(smartstick::config::kVibrationSimulationEnabled
        ? "Vibro motori rade u simulacijskom načinu."
        : "Vibro motori rade putem PWM izlaza.");
  }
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
  smartstick::logging::info(
      "Fizički mikrofon nije spojen; glasovni ulaz koristi simulaciju.");
}

void loop() {
  static unsigned long lastStatusAt = 0;
  static unsigned long lastBackendCheckAt = 0;
  static unsigned long lastRouteFetchAt = 0;
  static bool backendCheckAttempted = false;
  static bool routeFetchAttempted = false;
  static bool vibrationErrorReported = false;
  static unsigned long lastDeviationLogAt = 0;
  static bool deviationWasReported = false;
  static smartstick::navigation::DeviationSide lastDeviationSide =
      smartstick::navigation::DeviationSide::OnRoute;
  const unsigned long now = millis();

  networkManager.loop();
  if (!networkManager.isConnected()) {
    backendConnected = false;
  }

  if (!voiceSimulationTaskRunning && identityReady && backendConfigured &&
      networkManager.isConnected() &&
      (!backendCheckAttempted ||
       now - lastBackendCheckAt >= smartstick::config::kBackendCheckIntervalMs)) {
    lastBackendCheckAt = now;
    backendCheckAttempted = true;
    backendConnected = backendClient.checkConnection();
  }

  if (!voiceSimulationTaskRunning && backendConnected &&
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

      if (!voiceSimulationTaskRunning) {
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

  if (vibrationReady) {
    const bool activeDeviation = backendConnected && gpsSimulationStarted &&
        routeManager.hasActiveRoute() && deviationWasReported;
    const smartstick::navigation::DeviationSide vibrationSide = activeDeviation
        ? lastDeviationSide
        : smartstick::navigation::DeviationSide::OnRoute;
    if (!vibrationManager.update(vibrationSide, activeDeviation,
                                 static_cast<uint32_t>(now))) {
      if (!vibrationErrorReported) {
        smartstick::logging::error(
            "Neuspjelo upravljanje vibro motorima; pokušavam zaustaviti izlaze.");
        vibrationErrorReported = true;
      }
      vibrationManager.update(smartstick::navigation::DeviationSide::OnRoute,
                              false, static_cast<uint32_t>(now));
      vibrationReady = false;
    }
  }

  if (backendConnected && microphoneReady && !voiceSimulationAttempted) {
    voiceSimulationAttempted = true;
    voiceSimulationTaskRunning = true;
    const BaseType_t taskCreated = xTaskCreatePinnedToCore(
        microphoneSimulationTask,
        "smartstick_voice_sim",
        smartstick::config::kMicrophoneTaskStackBytes,
        nullptr,
        1,
        nullptr,
        0);
    if (taskCreated != pdPASS) {
      voiceSimulationTaskRunning = false;
      smartstick::logging::error("Nije moguće pokrenuti simulaciju glasovne naredbe.");
    }
  }

  delay(10);
}
