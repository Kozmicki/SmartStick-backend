#ifndef SMARTSTICK_PINS_H
#define SMARTSTICK_PINS_H

namespace smartstick {
namespace pins {

// -1 označava da pin nije odabran; ne spajati periferiju na ovu vrijednost.
constexpr int kUnassigned = -1;
constexpr int kGpsRx = kUnassigned;
constexpr int kGpsTx = kUnassigned;
constexpr int kMotorLeft = kUnassigned;
constexpr int kMotorRight = kUnassigned;

}
}

#endif
