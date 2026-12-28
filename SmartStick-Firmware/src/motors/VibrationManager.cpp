#include "VibrationManager.h"

#include "config.h"

namespace smartstick {
namespace motors {

VibrationManager::VibrationManager(MotorOutput& output)
    : output_(output),
      ready_(false),
      activeSide_(navigation::DeviationSide::OnRoute),
      patternStartedAt_(0),
      lastLeftDuty_(0),
      lastRightDuty_(0) {}

bool VibrationManager::begin() {
  ready_ = output_.begin();
  if (!ready_) {
    return false;
  }
  return setDuty(0, 0);
}

bool VibrationManager::update(navigation::DeviationSide side, bool outsideDeadZone,
                              uint32_t nowMs) {
  if (!ready_) {
    return false;
  }

  const navigation::DeviationSide requestedSide =
      outsideDeadZone &&
              (side == navigation::DeviationSide::Left ||
               side == navigation::DeviationSide::Right)
          ? side
          : navigation::DeviationSide::OnRoute;

  if (requestedSide == navigation::DeviationSide::OnRoute) {
    activeSide_ = navigation::DeviationSide::OnRoute;
    patternStartedAt_ = nowMs;
    return setDuty(0, 0);
  }

  if (requestedSide != activeSide_) {
    activeSide_ = requestedSide;
    patternStartedAt_ = nowMs;
  }

  const uint32_t elapsedMs = nowMs - patternStartedAt_;
  const bool pulseOn = config::kVibrationPulsePeriodMs > 0 &&
      elapsedMs % config::kVibrationPulsePeriodMs < config::kVibrationPulseOnMs;
  const uint8_t duty = pulseOn ? config::kVibrationActiveDuty : 0;
  return requestedSide == navigation::DeviationSide::Left
      ? setDuty(duty, 0)
      : setDuty(0, duty);
}

bool VibrationManager::setDuty(uint8_t leftDuty, uint8_t rightDuty) {
  if (lastLeftDuty_ == leftDuty && lastRightDuty_ == rightDuty) {
    return true;
  }
  if (!output_.write(leftDuty, rightDuty)) {
    return false;
  }
  lastLeftDuty_ = leftDuty;
  lastRightDuty_ = rightDuty;
  return true;
}

}
}
