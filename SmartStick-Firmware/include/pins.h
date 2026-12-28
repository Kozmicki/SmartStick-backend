#ifndef SMARTSTICK_PINS_H
#define SMARTSTICK_PINS_H

#include "config.h"

#ifndef SMARTSTICK_MOTOR_LEFT_PIN
#define SMARTSTICK_MOTOR_LEFT_PIN -1
#endif

#ifndef SMARTSTICK_MOTOR_RIGHT_PIN
#define SMARTSTICK_MOTOR_RIGHT_PIN -1
#endif

namespace smartstick {
namespace pins {

// -1 označava da pin nije odabran; ne spajati periferiju na ovu vrijednost.
constexpr int kUnassigned = -1;
constexpr int kGpsRx = kUnassigned;
constexpr int kGpsTx = kUnassigned;
constexpr int kMotorLeft = SMARTSTICK_MOTOR_LEFT_PIN;
constexpr int kMotorRight = SMARTSTICK_MOTOR_RIGHT_PIN;

}
}

#endif
