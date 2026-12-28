#include "MotorOutput.h"

#include <Arduino.h>

#include "config.h"
#include "utils/Logger.h"

namespace {

bool isSafeOutputPin(int pin) {
  if (pin < 0 || pin > 33) {
    return false;
  }

  switch (pin) {
    case 0:
    case 1:
    case 2:
    case 3:
    case 5:
    case 6:
    case 7:
    case 8:
    case 9:
    case 10:
    case 11:
    case 12:
    case 15:
      return false;
    default:
      return true;
  }
}

}

namespace smartstick {
namespace motors {

PwmMotorOutput::PwmMotorOutput(int leftPin, int rightPin)
    : leftPin_(leftPin), rightPin_(rightPin), configured_(false) {}

bool PwmMotorOutput::begin() {
  if (!isSafeOutputPin(leftPin_) || !isSafeOutputPin(rightPin_) ||
      leftPin_ == rightPin_) {
    logging::error(
        "PWM motora nije pokrenut: odaberite dva različita i sigurna GPIO izlaza.");
    return false;
  }

  if (!ledcAttach(leftPin_, config::kVibrationPwmFrequencyHz,
                  config::kVibrationPwmResolutionBits)) {
    logging::error("PWM lijevog vibro motora nije moguće pokrenuti.");
    return false;
  }
  if (!ledcAttach(rightPin_, config::kVibrationPwmFrequencyHz,
                  config::kVibrationPwmResolutionBits)) {
    ledcDetach(leftPin_);
    logging::error("PWM desnog vibro motora nije moguće pokrenuti.");
    return false;
  }

  configured_ = true;
  if (!write(0, 0)) {
    configured_ = false;
    ledcDetach(leftPin_);
    ledcDetach(rightPin_);
    return false;
  }
  logging::info("PWM izlazi vibro motora su spremni.");
  return true;
}

bool PwmMotorOutput::write(uint8_t leftDuty, uint8_t rightDuty) {
  if (!configured_) {
    return false;
  }

  const bool leftWritten = ledcWrite(leftPin_, leftDuty);
  const bool rightWritten = ledcWrite(rightPin_, rightDuty);
  if (!leftWritten || !rightWritten) {
    ledcWrite(leftPin_, 0);
    ledcWrite(rightPin_, 0);
    logging::error("PWM upis nije uspio; oba vibro motora su zaustavljena.");
    return false;
  }
  return true;
}

}
}
