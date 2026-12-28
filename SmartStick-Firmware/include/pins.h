#ifndef SMARTSTICK_PINS_H
#define SMARTSTICK_PINS_H

#include "config.h"

#ifndef SMARTSTICK_MOTOR_LEFT_PIN
#define SMARTSTICK_MOTOR_LEFT_PIN -1
#endif

#ifndef SMARTSTICK_MOTOR_RIGHT_PIN
#define SMARTSTICK_MOTOR_RIGHT_PIN -1
#endif

#ifndef SMARTSTICK_MICROPHONE_CLOCK_PIN
#define SMARTSTICK_MICROPHONE_CLOCK_PIN -1
#endif

#ifndef SMARTSTICK_MICROPHONE_WORD_SELECT_PIN
#define SMARTSTICK_MICROPHONE_WORD_SELECT_PIN -1
#endif

#ifndef SMARTSTICK_MICROPHONE_DATA_PIN
#define SMARTSTICK_MICROPHONE_DATA_PIN -1
#endif

#ifndef SMARTSTICK_VOICE_BUTTON_PIN
#define SMARTSTICK_VOICE_BUTTON_PIN -1
#endif

#ifndef SMARTSTICK_MICROPHONE_RIGHT_CHANNEL
#define SMARTSTICK_MICROPHONE_RIGHT_CHANNEL 0
#endif

namespace smartstick {
namespace pins {

// -1 označava da pin nije odabran; ne spajati periferiju na ovu vrijednost.
constexpr int kUnassigned = -1;
constexpr int kGpsRx = kUnassigned;
constexpr int kGpsTx = kUnassigned;
constexpr int kMotorLeft = SMARTSTICK_MOTOR_LEFT_PIN;
constexpr int kMotorRight = SMARTSTICK_MOTOR_RIGHT_PIN;
constexpr int kMicrophoneClock = SMARTSTICK_MICROPHONE_CLOCK_PIN;
constexpr int kMicrophoneWordSelect = SMARTSTICK_MICROPHONE_WORD_SELECT_PIN;
constexpr int kMicrophoneData = SMARTSTICK_MICROPHONE_DATA_PIN;
constexpr int kVoiceButton = SMARTSTICK_VOICE_BUTTON_PIN;
constexpr bool kMicrophoneRightChannel = SMARTSTICK_MICROPHONE_RIGHT_CHANNEL != 0;

}
}

#endif
