#include "esp_log.h"

#include "Logger.h"

namespace {

smartstick::logging::LogLevel minimumLevel = smartstick::logging::LogLevel::Info;
const char kLogTag[] = "SmartStick";

const char* levelName(smartstick::logging::LogLevel level) {
  switch (level) {
    case smartstick::logging::LogLevel::Error:
      return "GREŠKA";
    case smartstick::logging::LogLevel::Warning:
      return "UPOZORENJE";
    case smartstick::logging::LogLevel::Info:
      return "INFO";
    case smartstick::logging::LogLevel::Debug:
      return "OTKLANJANJE_POGREŠAKA";
    default:
      return "NEPOZNATA_RAZINA";
  }
}

}

namespace smartstick {
namespace logging {

void setMinimumLevel(LogLevel level) {
  minimumLevel = level;
}

void log(LogLevel level, const char* message) {
  if (static_cast<uint8_t>(level) > static_cast<uint8_t>(minimumLevel)) {
    return;
  }

  const char* text = message != nullptr ? message : "(prazna poruka)";
  switch (level) {
    case LogLevel::Error:
      ESP_LOGE(kLogTag, "[%s] %s", levelName(level), text);
      break;
    case LogLevel::Warning:
      ESP_LOGW(kLogTag, "[%s] %s", levelName(level), text);
      break;
    case LogLevel::Info:
      ESP_LOGI(kLogTag, "[%s] %s", levelName(level), text);
      break;
    case LogLevel::Debug:
      ESP_LOGD(kLogTag, "[%s] %s", levelName(level), text);
      break;
    default:
      ESP_LOGW(kLogTag, "[%s] %s", levelName(level), text);
      break;
  }
}

void error(const char* message) {
  log(LogLevel::Error, message);
}

void warning(const char* message) {
  log(LogLevel::Warning, message);
}

void info(const char* message) {
  log(LogLevel::Info, message);
}

void debug(const char* message) {
  log(LogLevel::Debug, message);
}

}
}
