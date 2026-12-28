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
      lastRightDuty_(0),
      outputUncertain_(false),
      feedbackActive_(false),
      feedbackPulseCount_(0),
      feedbackStartedAt_(0) {}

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

  if (outsideDeadZone) {
    cancelVoiceFeedback();
  } else if (feedbackActive_) {
    const uint32_t elapsedMs = nowMs - feedbackStartedAt_;
    const uint32_t durationMs = feedbackPulseCount_ * 240U - 120U;
    if (elapsedMs < durationMs) {
      activeSide_ = navigation::DeviationSide::OnRoute;
      const uint8_t duty = elapsedMs % 240U < 120U
          ? config::kVibrationActiveDuty
          : 0;
      return setDuty(duty, duty);
    }
    cancelVoiceFeedback();
  }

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

bool VibrationManager::startVoiceFeedback(VoiceFeedback feedback,
                                          bool navigationAlert,
                                          uint32_t nowMs) {
  if (!ready_ || navigationAlert || feedbackActive_) return false;
  switch (feedback) {
    case VoiceFeedback::Listening: feedbackPulseCount_ = 1; break;
    case VoiceFeedback::Success: feedbackPulseCount_ = 2; break;
    case VoiceFeedback::Failure: feedbackPulseCount_ = 3; break;
    default: return false;
  }
  feedbackStartedAt_ = nowMs;
  feedbackActive_ = true;
  return true;
}

bool VibrationManager::voiceFeedbackActive() const {
  return feedbackActive_;
}

void VibrationManager::cancelVoiceFeedback() {
  feedbackActive_ = false;
}

bool VibrationManager::setDuty(uint8_t leftDuty, uint8_t rightDuty) {
  if (!outputUncertain_ && lastLeftDuty_ == leftDuty && lastRightDuty_ == rightDuty) {
    return true;
  }
  if (!output_.write(leftDuty, rightDuty)) {
    outputUncertain_ = true;
    return false;
  }
  lastLeftDuty_ = leftDuty;
  lastRightDuty_ = rightDuty;
  outputUncertain_ = false;
  return true;
}

}
}
