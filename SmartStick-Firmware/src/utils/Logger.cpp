#include <Arduino.h>

#include "Logger.h"

namespace {

smartstick::logging::LogLevel minimumLevel = smartstick::logging::LogLevel::Info;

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

  Serial.print('[');
  Serial.print(levelName(level));
  Serial.print("] ");
  Serial.println(message != nullptr ? message : "(prazna poruka)");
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
