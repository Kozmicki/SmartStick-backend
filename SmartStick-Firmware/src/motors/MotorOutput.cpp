#include "MotorOutput.h"

#include <stdio.h>

#include "utils/Logger.h"

namespace smartstick {
namespace motors {

SimulatedMotorOutput::SimulatedMotorOutput() : leftDuty_(0), rightDuty_(0) {}

bool SimulatedMotorOutput::begin() {
  leftDuty_ = 0;
  rightDuty_ = 0;
  logging::info("Simulacija vibro motora je spremna; fizički izlazi su isključeni.");
  return true;
}

bool SimulatedMotorOutput::write(uint8_t leftDuty, uint8_t rightDuty) {
  if (leftDuty_ == leftDuty && rightDuty_ == rightDuty) {
    return true;
  }

  char line[112];
  snprintf(line, sizeof(line),
      "SIMULACIJA VIBRACIJE: lijevi motor %u/255, desni motor %u/255.",
      static_cast<unsigned int>(leftDuty), static_cast<unsigned int>(rightDuty));
  logging::info(line);
  leftDuty_ = leftDuty;
  rightDuty_ = rightDuty;
  return true;
}

}
}
