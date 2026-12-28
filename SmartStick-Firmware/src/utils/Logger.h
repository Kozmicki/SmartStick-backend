#ifndef SMARTSTICK_LOGGER_H
#define SMARTSTICK_LOGGER_H

#include <stdint.h>

namespace smartstick {
namespace logging {

enum class LogLevel : uint8_t {
  Error = 0,
  Warning = 1,
  Info = 2,
  Debug = 3
};

void setMinimumLevel(LogLevel level);
void log(LogLevel level, const char* message);
void error(const char* message);
void warning(const char* message);
void info(const char* message);
void debug(const char* message);

}
}

#endif
