#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <stdio.h>
#include <atomic>
#include <cstdlib>
#include <cstring>

#include "driver/gpio.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "nvs_flash.h"

#include "config.h"
#include "audio/MicrophoneManager.h"
#include "audio/I2sMicrophone.h"
#include "audio/VoiceButton.h"
#include "audio/VoiceCommand.h"
#include "gps/GPSManager.h"
#include "gps/GPSSimulator.h"
#include "identity/DeviceIdentity.h"
#include "motors/MotorOutput.h"
#include "motors/VibrationManager.h"
#include "motors/VoiceFeedbackCoordinator.h"
#include "navigation/NavigationSignal.h"
#include "navigation/NavigationState.h"
#include "navigation/RouteConfirmation.h"
#include "navigation/RouteManager.h"
#include "network/BackendClient.h"
#include "network/BackendCheckSchedule.h"
#include "network/NetworkManager.h"
#include "pins.h"
#include "telemetry/LatestLocation.h"
#include "telemetry/NvsSosStorage.h"
#include "telemetry/SensorSchedule.h"
#include "telemetry/SosQueueDiagnostics.h"
#include "utils/Logger.h"

namespace {

smartstick::identity::DeviceIdentity deviceIdentity;
smartstick::navigation::RouteManager routeManager;
smartstick::navigation::RouteConfirmation routeConfirmation;
smartstick::gps::GPSSimulator gpsSimulator(
    routeManager,
    smartstick::config::kGpsSimulationStartLatitude,
    smartstick::config::kGpsSimulationStartLongitude,
    smartstick::config::kGpsSimulationStepMeters,
    smartstick::config::kGpsSimulationIntervalMs,
    smartstick::config::kGpsSimulationAccuracyMeters);
smartstick::gps::GPSManager gpsManager(gpsSimulator);
smartstick::telemetry::LatestLocation latestLocation;
smartstick::telemetry::NvsSosStorage sosStorage;
smartstick::telemetry::SosQueue<smartstick::telemetry::NvsSosStorage> sosQueue(sosStorage);
smartstick::navigation::NavigationState navigationState(
    smartstick::config::kGpsFilterSmoothingFactor,
    smartstick::config::kGpsFilterMaximumAccuracyMeters,
    smartstick::config::kRouteDeviationDeadZoneMeters);
smartstick::motors::SimulatedMotorOutput simulatedMotorOutput;
smartstick::motors::PwmMotorOutput pwmMotorOutput(
    smartstick::pins::kMotorLeft, smartstick::pins::kMotorRight);
smartstick::motors::MotorOutput& selectedMotorOutput =
    smartstick::config::kVibrationSimulationEnabled
        ? static_cast<smartstick::motors::MotorOutput&>(simulatedMotorOutput)
        : static_cast<smartstick::motors::MotorOutput&>(pwmMotorOutput);
smartstick::motors::VibrationManager vibrationManager(selectedMotorOutput);
smartstick::motors::VoiceFeedbackCoordinator voiceFeedback(vibrationManager);
smartstick::audio::MicrophoneManager microphoneManager;
smartstick::audio::I2sMicrophone i2sMicrophone;
smartstick::audio::VoiceButton voiceButton;
smartstick::network::NetworkManager networkManager;
smartstick::network::BackendClient backendClient(networkManager);
bool identityReady = false;
bool vibrationReady = false;
bool microphoneReady = false;
bool voiceButtonReady = false;
bool networkConfigured = false;
bool backendConfigured = false;
bool backendConnected = false;
bool gpsSimulationStartAttempted = false;
bool gpsSimulationStarted = false;
bool gpsSimulationCompletionLogged = false;
bool voiceSimulationAttempted = false;
std::atomic<bool> voiceTaskRunning(false);
smartstick::navigation::NavigationSignal navigationSignal(
    smartstick::config::kGpsSimulationNavigationTimeoutMs);
std::atomic<bool> vibrationTaskFailed(false);
std::atomic<bool> navigationSignalExpired(false);
std::atomic<bool> voiceFeedbackSkipped(false);
bool vibrationTaskCreated = false;
char deviceName[32] = {};

uint64_t buttonPinMask(int pin) {
  if (pin < 0 || pin > 33) {
    smartstick::logging::error("GPIO tipke nije valjan.");
    return 0;
  }
  return 1ULL << static_cast<unsigned int>(pin);
}

bool requestVoiceOutcome(bool success) {
  if (!vibrationTaskCreated || vibrationTaskFailed ||
      !voiceFeedback.requestOutcome(success)) {
    smartstick::logging::warning("Vibracijsku potvrdu nije moguće pokrenuti.");
    return false;
  }
  return true;
}

void vibrationTask(void*) {
  while (!vibrationTaskFailed) {
    const uint64_t timeMs = static_cast<uint64_t>(esp_timer_get_time() / 1000);
    const uint32_t nowMs = static_cast<uint32_t>(timeMs);
    bool expired = false;
    const smartstick::navigation::DeviationSide side =
        navigationSignal.read(timeMs, expired);
    const bool navigationAlert = side != smartstick::navigation::DeviationSide::OnRoute;
    const smartstick::motors::FeedbackUpdate result =
        voiceFeedback.update(side, navigationAlert, nowMs);
    if (expired) navigationSignalExpired = true;
    if (result == smartstick::motors::FeedbackUpdate::Skipped) {
      voiceFeedbackSkipped = true;
    } else if (result == smartstick::motors::FeedbackUpdate::OutputFailed) {
      vibrationManager.cancelVoiceFeedback();
      if (!vibrationManager.update(smartstick::navigation::DeviationSide::OnRoute,
                                   false, nowMs)) {
        smartstick::logging::error("Vibro izlaze nije moguće zaustaviti.");
      }
      vibrationTaskFailed = true;
      smartstick::logging::error("Upravljanje vibro motorima nije uspjelo.");
      break;
    }
    vTaskDelay(pdMS_TO_TICKS(10));
  }
  vibrationManager.cancelVoiceFeedback();
  if (!vibrationManager.update(smartstick::navigation::DeviationSide::OnRoute,
                               false, static_cast<uint32_t>(esp_timer_get_time() / 1000))) {
    smartstick::logging::error("Vibro izlaze nije moguće zaustaviti.");
  }
  vTaskDelete(nullptr);
}

bool waitForListeningFeedback() {
  if (!vibrationTaskCreated || vibrationTaskFailed ||
      !voiceFeedback.requestListening()) {
    smartstick::logging::warning("Početnu vibraciju nije moguće pokrenuti.");
    return false;
  }
  const uint32_t startedAt = static_cast<uint32_t>(esp_timer_get_time() / 1000);
  while (true) {
    const smartstick::motors::ListeningFeedback status = voiceFeedback.listeningStatus();
    if (status == smartstick::motors::ListeningFeedback::Done ||
        status == smartstick::motors::ListeningFeedback::Skipped) {
      return true;
    }
    if (status == smartstick::motors::ListeningFeedback::Failed || vibrationTaskFailed) {
      return false;
    }
    if (static_cast<uint32_t>(esp_timer_get_time() / 1000) - startedAt >= 2000U) {
      voiceFeedback.cancelListening();
      vibrationTaskFailed = true;
      smartstick::logging::error("Isteklo je vrijeme čekanja početne vibracije.");
      return false;
    }
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

void microphoneSimulationTask(void*) {
  const uint8_t* audio = nullptr;
  size_t audioLength = 0;
  if (microphoneManager.capture(audio, audioLength)) {
    backendClient.sendVoiceCommand(audio, audioLength);
  } else {
    smartstick::logging::error("Simulirani zvučni zapis nije moguće izraditi.");
  }
  voiceTaskRunning = false;
  vTaskDelete(nullptr);
}

void microphoneRecordingTask(void*) {
  uint8_t* audio = static_cast<uint8_t*>(
      std::malloc(smartstick::audio::kVoiceWavCapacity));
  if (audio == nullptr) {
    smartstick::logging::error("Nema dovoljno memorije za snimanje glasovne naredbe.");
    requestVoiceOutcome(false);
  } else if (!waitForListeningFeedback()) {
    smartstick::logging::error("Snimanje nije pokrenuto jer vibracijska potvrda nije dostupna.");
    std::free(audio);
  } else {
    const smartstick::audio::VoiceCommandResult result = smartstick::audio::runVoiceCommand(
        i2sMicrophone, backendClient, audio, smartstick::audio::kVoiceWavCapacity);
    if (result == smartstick::audio::VoiceCommandResult::NoSpeech) {
      smartstick::logging::warning("Govor nije prepoznat; pritisnite tipku za novi pokušaj.");
    } else if (result == smartstick::audio::VoiceCommandResult::TooLong) {
      smartstick::logging::warning("Snimka je preduga; pritisnite tipku i pokušajte ponovno.");
    } else if (result == smartstick::audio::VoiceCommandResult::SendFailed) {
      smartstick::logging::warning("Glasovna naredba nije uspješno obrađena.");
    } else if (result != smartstick::audio::VoiceCommandResult::Complete) {
      smartstick::logging::error("Snimanje glasovne naredbe nije uspjelo.");
    }
    std::free(audio);
    requestVoiceOutcome(result == smartstick::audio::VoiceCommandResult::Complete);
  }
  voiceTaskRunning = false;
  vTaskDelete(nullptr);
}

void reportSosQueue() {
  struct Logger {
    void error(const char* message) { smartstick::logging::error(message); }
    void warning(const char* message) { smartstick::logging::warning(message); }
    void info(const char* message) { smartstick::logging::info(message); }
  };
  static smartstick::telemetry::SosQueueDiagnostics diagnostics;
  Logger logger;
  diagnostics.report(sosQueue, logger);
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
  } else if (!smartstick::config::kExperimentalVoiceEnabled) {
    smartstick::logging::warning("Eksperimentalni stvarni glasovni ulaz je isključen.");
  } else if (!smartstick::audio::validVoicePins(
                 smartstick::pins::kMicrophoneClock,
                 smartstick::pins::kMicrophoneWordSelect,
                 smartstick::pins::kMicrophoneData,
                 smartstick::pins::kVoiceButton,
                 smartstick::pins::kMotorLeft,
                 smartstick::pins::kMotorRight)) {
    smartstick::logging::error(
        "Mikrofon nije pokrenut: odaberite sigurne i različite GPIO pinove.");
  } else {
    gpio_config_t buttonConfig = {};
    buttonConfig.pin_bit_mask = buttonPinMask(smartstick::pins::kVoiceButton);
    buttonConfig.mode = GPIO_MODE_INPUT;
    buttonConfig.pull_up_en = GPIO_PULLUP_ENABLE;
    buttonConfig.pull_down_en = GPIO_PULLDOWN_DISABLE;
    buttonConfig.intr_type = GPIO_INTR_DISABLE;
    if (gpio_config(&buttonConfig) != ESP_OK) {
      smartstick::logging::error("Tipku za glasovne naredbe nije moguće postaviti.");
    } else {
      microphoneReady = i2sMicrophone.begin(
          smartstick::pins::kMicrophoneClock,
          smartstick::pins::kMicrophoneWordSelect,
          smartstick::pins::kMicrophoneData,
          smartstick::pins::kMicrophoneRightChannel);
      voiceButtonReady = microphoneReady;
      if (microphoneReady) {
        smartstick::logging::info(
            "Eksperimentalni I2S mikrofon je konfiguriran; snimanje počinje pritiskom tipke.");
      }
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
  if (vibrationReady) {
    const BaseType_t taskCreated = xTaskCreatePinnedToCore(
        vibrationTask, "smartstick_vibration", 4096, nullptr, 2, nullptr, 0);
    if (taskCreated == pdPASS) {
      vibrationTaskCreated = true;
    } else {
      vibrationReady = false;
      voiceButtonReady = false;
      smartstick::logging::error("Zadatak za upravljanje vibracijama nije moguće pokrenuti.");
    }
  } else if (voiceButtonReady) {
    voiceButtonReady = false;
    smartstick::logging::error("Glasovna tipka je isključena jer vibro izlaz nije spreman.");
  }
  smartstick::logging::info("Faza 6: pokretanje navigacije i mrežne komunikacije.");
  if (!sosQueue.begin()) {
    smartstick::logging::error(
        "Trajni SOS red nije dostupan; SOS događaji ne mogu se spremiti ni slati.");
  }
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
  if (smartstick::config::kMicrophoneSimulationEnabled) {
    smartstick::logging::info("Glasovni ulaz koristi simulaciju.");
  }
}

void loop() {
  static unsigned long lastStatusAt = 0;
  static unsigned long lastBackendCheckAt = 0;
  static unsigned long lastRouteFetchAt = 0;
  static bool backendCheckAttempted = false;
  static bool routeFetchAttempted = false;
  static bool pageAdvanceAttempted = false;
  static bool wasNetworkConnected = false;
  static bool sensorConfigAttempted = false;
  static bool sosSendAttempted = false;
  static unsigned long lastSosSendAt = 0;
  static unsigned long lastSensorConfigAt = 0;
  static smartstick::telemetry::SensorSchedule sensorSchedule(
      smartstick::config::kSimulatedSensorsIntervalMs);
  static uint32_t lastSimulationRouteRevision = 0;
  static uint64_t lastNavigationFixAt = 0;
  static bool hasNavigationFix = false;
  static unsigned long lastDeviationLogAt = 0;
  static bool deviationWasReported = false;
  static smartstick::navigation::DeviationSide lastDeviationSide =
      smartstick::navigation::DeviationSide::OnRoute;
  const unsigned long now =
      static_cast<unsigned long>(esp_timer_get_time() / 1000);

  if (navigationSignalExpired.exchange(false)) {
    smartstick::logging::warning(
        "GPS očitanje je zastarjelo; navigacijska naredba je poništena.");
  }
  if (voiceFeedbackSkipped.exchange(false)) {
    smartstick::logging::warning(
        "Vibracijska potvrda je preskočena zbog navigacije ili druge potvrde.");
  }
  networkManager.loop();
  const bool networkConnected = networkManager.isConnected();
  if (!networkConnected) {
    backendConnected = false;
    navigationSignal.clear();
    backendCheckAttempted = false;
    sensorSchedule.reset();
    sensorConfigAttempted = false;
  } else if (!wasNetworkConnected) {
    backendCheckAttempted = false;
    routeFetchAttempted = false;
  }
  wasNetworkConnected = networkConnected;

  if (!voiceTaskRunning && identityReady && backendConfigured &&
      networkConnected && smartstick::network::backendCheckDue(
          static_cast<uint32_t>(now), static_cast<uint32_t>(lastBackendCheckAt),
          smartstick::config::kBackendCheckIntervalMs, backendCheckAttempted)) {
    lastBackendCheckAt = now;
    backendCheckAttempted = true;
    char assignedPersonId[smartstick::telemetry::kSosPersonIdLength + 1] = {};
    char assignmentId[smartstick::telemetry::kSosPersonIdLength + 1] = {};
    backendConnected = backendClient.checkConnection(assignedPersonId, assignmentId);
    if (backendConnected && sosQueue.ready()) {
      const bool saved = assignedPersonId[0] != '\0'
          ? sosQueue.setPerson(assignedPersonId, assignmentId)
          : sosQueue.clearPerson();
      if (!saved) {
        smartstick::logging::error("Stanje dodjele nije moguće spremiti u SOS red; SOS je zaustavljen.");
      }
    }
    if (!backendConnected) navigationSignal.clear();
  }

  const bool needsNextRoutePage = gpsSimulationStarted && gpsManager.isFinished() &&
      routeManager.hasNextPage() && !latestLocation.hasPending();
  if (!needsNextRoutePage) pageAdvanceAttempted = false;
  if (!voiceTaskRunning && backendConnected &&
      (!routeFetchAttempted ||
       (needsNextRoutePage && !pageAdvanceAttempted) ||
       now - lastRouteFetchAt >= smartstick::config::kNavigationRouteCheckIntervalMs)) {
    routeFetchAttempted = true;
    lastRouteFetchAt = now;
    if (needsNextRoutePage) pageAdvanceAttempted = true;
    routeConfirmation.routeChecked(
        backendClient.fetchActiveRoute(routeManager, needsNextRoutePage));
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
      navigationState.synchronizeRoute(routeManager);
      hasNavigationFix = false;
      deviationWasReported = false;
      lastDeviationSide = smartstick::navigation::DeviationSide::OnRoute;
      navigationSignal.clear();
      if (routeManager.hasActiveRoute()) {
        gpsSimulationCompletionLogged = false;
      }
    }
    smartstick::gps::GpsFix fix = {};
    if (gpsManager.poll(fix)) {
      const uint64_t fixAt = static_cast<uint64_t>(esp_timer_get_time() / 1000);
      if (hasNavigationFix &&
          fixAt - lastNavigationFixAt >= smartstick::config::kGpsSimulationNavigationTimeoutMs) {
        navigationState.reset();
        hasNavigationFix = false;
      }
      if (routeManager.hasActiveRoute()) {
        std::memcpy(fix.simulationRouteId, routeManager.sessionId(),
                    sizeof(fix.simulationRouteId));
        fix.simulationRouteComplete = gpsManager.isFinished() &&
            !routeManager.hasNextPage();
      }
      latestLocation.update(fix);
      if (navigationState.update(fix, routeManager)) {
        lastNavigationFixAt = fixAt;
        hasNavigationFix = true;
        const smartstick::navigation::DeviationResult& deviation = navigationState.result();
        if (backendConnected && deviation.outsideDeadZone) {
          navigationSignal.publish(deviation.side, fixAt);
        } else {
          navigationSignal.clear();
        }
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
      } else {
        hasNavigationFix = false;
        if (routeManager.hasActiveRoute()) {
          smartstick::logging::warning(
              "GPS ili ruta nisu valjani; prethodno navigacijsko odstupanje je poništeno.");
        }
        deviationWasReported = false;
        lastDeviationSide = smartstick::navigation::DeviationSide::OnRoute;
        navigationSignal.clear();
      }

    }
  }

  reportSosQueue();
  const unsigned long sosNow =
      static_cast<unsigned long>(esp_timer_get_time() / 1000);
  if (sosQueue.ready() && sosQueue.count() > 0 && backendConnected &&
      !voiceTaskRunning && (!sosSendAttempted ||
      sosNow - lastSosSendAt >= smartstick::config::kSosRetryIntervalMs)) {
    sosSendAttempted = true;
    lastSosSendAt = sosNow;
    const smartstick::telemetry::SosSendResult sosResult =
        sosQueue.send(true, backendClient);
    smartstick::network::updateBackendCheckAfterSos(sosResult, backendCheckAttempted);
    if (sosResult == smartstick::telemetry::SosSendResult::SendFailed) {
      backendConnected = false;
      navigationSignal.clear();
    } else if (sosResult == smartstick::telemetry::SosSendResult::AssignmentMismatch ||
               sosResult == smartstick::telemetry::SosSendResult::ServerAssignmentMismatch) {
      smartstick::logging::warning(
          sosQueue.headState() == smartstick::telemetry::SosHeadState::Unconfirmed
              ? "Trenutačna SOS dodjela nije potvrđena; događaj ostaje u redu."
              : "SOS pripada prethodnoj dodjeli; događaj ostaje u redu.");
    } else if (sosResult == smartstick::telemetry::SosSendResult::Unbound) {
      smartstick::logging::warning("SOS nema potvrđenu osobu; događaj ostaje u redu.");
    } else if (sosResult == smartstick::telemetry::SosSendResult::StorageFailed) {
      smartstick::logging::error(
          "SOS red nije moguće spremiti; slanje je zaustavljeno do ponovnog pokretanja.");
    }
  }

  reportSosQueue();

  smartstick::gps::GpsFix sentFix = {};
  const smartstick::telemetry::SendResult locationResult = latestLocation.send(
      backendConnected && !voiceTaskRunning, backendClient, sentFix);
  if (locationResult == smartstick::telemetry::SendResult::Sent) {
    char locationLine[128];
    snprintf(locationLine, sizeof(locationLine),
        "SIMULACIJA GPS: %.7f, %.7f; brzina %.1f m/s.",
        sentFix.latitude, sentFix.longitude, sentFix.speedMetersPerSecond);
    smartstick::logging::info(locationLine);
    if (sentFix.simulationRouteComplete && routeManager.hasActiveRoute() &&
        std::strcmp(sentFix.simulationRouteId, routeManager.sessionId()) == 0 &&
        !gpsSimulationCompletionLogged) {
      gpsSimulationCompletionLogged = true;
      smartstick::logging::info("GPS simulacija je stigla do završne koordinate.");
    }
  } else if (locationResult == smartstick::telemetry::SendResult::Failed) {
    backendConnected = false;
    navigationSignal.clear();
  }

  const uint32_t sensorNow = static_cast<uint32_t>(esp_timer_get_time() / 1000);
  if (backendConnected && !voiceTaskRunning && sensorSchedule.due(sensorNow)) {
    sensorSchedule.recordAttempt(sensorNow);
    if (!backendClient.sendSimulatedSensors(gpsSimulationStarted)) {
      backendConnected = false;
      navigationSignal.clear();
    }
  }

  const unsigned long sensorConfigNow =
      static_cast<unsigned long>(esp_timer_get_time() / 1000);
  if (backendConnected && !voiceTaskRunning &&
      (!sensorConfigAttempted ||
       sensorConfigNow - lastSensorConfigAt >= smartstick::config::kBackendCheckIntervalMs)) {
    sensorConfigAttempted = true;
    lastSensorConfigAt = sensorConfigNow;
    uint32_t receivedIntervalMs = sensorSchedule.intervalMs();
    if (backendClient.fetchSensorInterval(receivedIntervalMs)) {
      if (receivedIntervalMs != sensorSchedule.intervalMs()) {
        sensorSchedule.setIntervalMs(receivedIntervalMs);
        smartstick::logging::info("Ažuriran je interval simuliranih senzora.");
      }
    } else {
      smartstick::logging::warning(
          "Zadržava se postojeći interval simuliranih senzora.");
    }
  }

  const smartstick::navigation::RouteConfirmationChange routeConfirmationChange =
      routeConfirmation.update(routeManager.hasActiveRoute(), backendConnected);
  if (routeConfirmationChange ==
      smartstick::navigation::RouteConfirmationChange::Unconfirmed) {
    smartstick::logging::warning(
        "SIMULACIJA: ruta u RAM-u nije potvrđena i može biti zastarjela; "
        "bez veze s backendom navigacijske vibracije su isključene.");
  } else if (routeConfirmationChange ==
             smartstick::navigation::RouteConfirmationChange::Confirmed) {
    smartstick::logging::info("SIMULACIJA: ruta je ponovno potvrđena na backendu.");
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

  if (vibrationReady && vibrationTaskFailed) {
    vibrationReady = false;
    voiceButtonReady = false;
    smartstick::logging::error("Glasovni ulaz je isključen zbog greške vibro izlaza.");
  }
  if (smartstick::config::kMicrophoneSimulationEnabled &&
      backendConnected && microphoneReady && !voiceSimulationAttempted) {
    voiceSimulationAttempted = true;
    voiceTaskRunning = true;
    const BaseType_t taskCreated = xTaskCreatePinnedToCore(
        microphoneSimulationTask,
        "smartstick_voice_sim",
        smartstick::config::kMicrophoneTaskStackBytes,
        nullptr,
        1,
        nullptr,
        0);
    if (taskCreated != pdPASS) {
      voiceTaskRunning = false;
      smartstick::logging::error("Nije moguće pokrenuti simulaciju glasovne naredbe.");
    }
  }
  if (voiceButtonReady && voiceButton.update(
          gpio_get_level(static_cast<gpio_num_t>(smartstick::pins::kVoiceButton)) == 0,
          static_cast<uint32_t>(now))) {
    if (voiceTaskRunning) {
      smartstick::logging::warning("Glasovna naredba je već u obradi.");
    } else if (!backendConnected) {
      smartstick::logging::warning("Glasovna naredba nije dostupna bez veze s backendom.");
      requestVoiceOutcome(false);
    } else {
      voiceTaskRunning = true;
      const BaseType_t taskCreated = xTaskCreatePinnedToCore(
          microphoneRecordingTask,
          "smartstick_voice",
          smartstick::config::kMicrophoneTaskStackBytes,
          nullptr,
          1,
          nullptr,
          0);
      if (taskCreated != pdPASS) {
        voiceTaskRunning = false;
        smartstick::logging::error("Nije moguće pokrenuti snimanje glasovne naredbe.");
        requestVoiceOutcome(false);
      }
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
