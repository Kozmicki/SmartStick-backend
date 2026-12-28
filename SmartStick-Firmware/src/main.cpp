#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <stdio.h>
#include <atomic>

#include "esp_event.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "nvs_flash.h"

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
#include "telemetry/LatestLocation.h"
#include "utils/Logger.h"

namespace {

smartstick::identity::DeviceIdentity deviceIdentity;
smartstick::navigation::RouteManager routeManager;
smartstick::gps::GPSSimulator gpsSimulator(
    routeManager,
    smartstick::config::kGpsSimulationStartLatitude,
    smartstick::config::kGpsSimulationStartLongitude,
    smartstick::config::kGpsSimulationStepMeters,
    smartstick::config::kGpsSimulationIntervalMs,
    smartstick::config::kGpsSimulationAccuracyMeters);
smartstick::gps::GPSManager gpsManager(gpsSimulator);
smartstick::telemetry::LatestLocation latestLocation;
smartstick::gps::GpsFilter gpsFilter(
    smartstick::config::kGpsFilterSmoothingFactor,
    smartstick::config::kGpsFilterMaximumAccuracyMeters);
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
std::atomic<bool> voiceSimulationTaskRunning(false);
char deviceName[32] = {};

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
    snprintf(deviceName, sizeof(deviceName), "SmartStick%.6s",
             deviceIdentity.serialNumber());
    char nameLine[64];
    snprintf(nameLine, sizeof(nameLine), "Naziv Bluetooth/Wi-Fi uređaja: %s",
             deviceName);
    smartstick::logging::info(nameLine);
  } else {
    smartstick::logging::error("Identitet nije moguće učitati ili trajno spremiti.");
  }
  networkConfigured = identityReady && networkManager.begin(deviceName);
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
  static bool wasNetworkConnected = false;
  static bool simulatedSensorsAttempted = false;
  static unsigned long lastSimulatedSensorsAt = 0;
  static bool vibrationErrorReported = false;
  static uint32_t lastSimulationRouteRevision = 0;
  static unsigned long lastDeviationLogAt = 0;
  static bool deviationWasReported = false;
  static smartstick::navigation::DeviationSide lastDeviationSide =
      smartstick::navigation::DeviationSide::OnRoute;
  const unsigned long now =
      static_cast<unsigned long>(esp_timer_get_time() / 1000);

  networkManager.loop();
  const bool networkConnected = networkManager.isConnected();
  if (!networkConnected) {
    backendConnected = false;
    backendCheckAttempted = false;
    simulatedSensorsAttempted = false;
  } else if (!wasNetworkConnected) {
    backendCheckAttempted = false;
    routeFetchAttempted = false;
  }
  wasNetworkConnected = networkConnected;

  if (!voiceSimulationTaskRunning && identityReady && backendConfigured &&
      networkConnected &&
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
      smartstick::logging::info("GPS simulacija prati aktivnu pješačku rutu.");
    } else {
      smartstick::logging::error("GPS simulaciju nije moguće pokrenuti.");
    }
  }

  if (gpsSimulationStarted) {
    if (lastSimulationRouteRevision != routeManager.revision()) {
      lastSimulationRouteRevision = routeManager.revision();
      if (routeManager.hasActiveRoute()) {
        gpsSimulationCompletionLogged = false;
      }
    }
    smartstick::gps::GpsFix fix = {};
    if (gpsManager.poll(fix)) {
      latestLocation.update(fix);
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

    }
  }

  smartstick::gps::GpsFix sentFix = {};
  const smartstick::telemetry::SendResult locationResult = latestLocation.send(
      backendConnected && !voiceSimulationTaskRunning, backendClient, sentFix);
  if (locationResult == smartstick::telemetry::SendResult::Sent) {
    char locationLine[128];
    snprintf(locationLine, sizeof(locationLine),
        "SIMULACIJA GPS: %.7f, %.7f; brzina %.1f m/s.",
        sentFix.latitude, sentFix.longitude, sentFix.speedMetersPerSecond);
    smartstick::logging::info(locationLine);
    if (gpsManager.isFinished() && !gpsSimulationCompletionLogged) {
      gpsSimulationCompletionLogged = true;
      smartstick::logging::info("GPS simulacija je stigla do završne koordinate.");
    }
  } else if (locationResult == smartstick::telemetry::SendResult::Failed) {
    backendConnected = false;
  }

  if (backendConnected && !voiceSimulationTaskRunning &&
      (!simulatedSensorsAttempted ||
       now - lastSimulatedSensorsAt >= smartstick::config::kSimulatedSensorsIntervalMs)) {
    simulatedSensorsAttempted = true;
    lastSimulatedSensorsAt = now;
    if (!backendClient.sendSimulatedSensors(gpsSimulationStarted)) {
      backendConnected = false;
    }
  }

  if (now - lastStatusAt >= smartstick::config::kStatusIntervalMs) {
    lastStatusAt = now;
    if (!identityReady) {
      smartstick::logging::info("STANJE: identitet nije dostupan.");
    } else if (!networkConfigured) {
      smartstick::logging::info("STANJE: mrežni profili nisu konfigurirani.");
    } else if (!networkManager.isConnected()) {
      smartstick::logging::info("STANJE: čeka se Bluetooth PAN ili Wi-Fi veza.");
    } else if (!backendConfigured) {
      smartstick::logging::info("STANJE: mrežna veza radi; konfiguracija poslužitelja nije potpuna.");
    } else {
      smartstick::logging::info(backendConnected
          ? "STANJE: veza s lokalnim poslužiteljem je potvrđena."
          : "STANJE: mreža radi; čeka se potvrda lokalnog poslužitelja.");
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
}

extern "C" void app_main(void) {
  const esp_err_t result = nvs_flash_init();
  if (result != ESP_OK) {
    smartstick::logging::error(
        "NVS pohranu nije moguće pokrenuti; postojeći identitet nije obrisan.");
    return;
  }

  esp_err_t platformResult = esp_netif_init();
  if (platformResult != ESP_OK && platformResult != ESP_ERR_INVALID_STATE) {
    smartstick::logging::error("Mrežni TCP/IP stog nije moguće pokrenuti.");
    return;
  }
  platformResult = esp_event_loop_create_default();
  if (platformResult != ESP_OK && platformResult != ESP_ERR_INVALID_STATE) {
    smartstick::logging::error("ESP događajnu petlju nije moguće pokrenuti.");
    return;
  }

  setup();
  while (true) {
    loop();
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}
