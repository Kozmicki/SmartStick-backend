#ifndef SMARTSTICK_VIBRATION_MANAGER_H
#define SMARTSTICK_VIBRATION_MANAGER_H

#include <stdint.h>

#include "motors/MotorOutput.h"
#include "navigation/DeviationDetector.h"

namespace smartstick {
namespace motors {

class VibrationManager {
 public:
  explicit VibrationManager(MotorOutput& output);

  bool begin();
  bool update(navigation::DeviationSide side, bool outsideDeadZone,
              uint32_t nowMs);

 private:
  bool setDuty(uint8_t leftDuty, uint8_t rightDuty);

  MotorOutput& output_;
  bool ready_;
  navigation::DeviationSide activeSide_;
  uint32_t patternStartedAt_;
  uint8_t lastLeftDuty_;
  uint8_t lastRightDuty_;
};

}
}

#endif
