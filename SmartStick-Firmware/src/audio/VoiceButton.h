#ifndef SMARTSTICK_VOICE_BUTTON_H
#define SMARTSTICK_VOICE_BUTTON_H

#include <stddef.h>
#include <stdint.h>

namespace smartstick {
namespace audio {

class VoiceButton {
 public:
  VoiceButton()
      : initialized_(false), rawPressed_(false), stablePressed_(false),
        armed_(false), changedAt_(0) {}

  bool update(bool pressed, uint32_t nowMs) {
    if (!initialized_) {
      initialized_ = true;
      rawPressed_ = pressed;
      stablePressed_ = pressed;
      changedAt_ = nowMs;
      return false;
    }
    if (pressed != rawPressed_) {
      rawPressed_ = pressed;
      changedAt_ = nowMs;
    }
    if (static_cast<uint32_t>(nowMs - changedAt_) < 50) return false;
    if (!rawPressed_) {
      stablePressed_ = false;
      armed_ = true;
      return false;
    }
    if (!stablePressed_) {
      stablePressed_ = true;
      if (armed_) {
        armed_ = false;
        return true;
      }
    }
    return false;
  }

 private:
  bool initialized_;
  bool rawPressed_;
  bool stablePressed_;
  bool armed_;
  uint32_t changedAt_;
};

inline bool safeVoicePin(int pin, bool inputOnlyAllowed) {
  switch (pin) {
    case 4: case 13: case 14: case 16: case 17:
    case 18: case 19: case 21: case 22: case 23:
    case 25: case 26: case 27: case 32: case 33:
      return true;
    case 34: case 35: case 36: case 39:
      return inputOnlyAllowed;
    default:
      return false;
  }
}

inline bool validVoicePins(int clock, int wordSelect, int data, int button,
                           int leftMotor, int rightMotor) {
  const int pins[] = {clock, wordSelect, data, button};
  if (!safeVoicePin(clock, false) || !safeVoicePin(wordSelect, false) ||
      !safeVoicePin(data, true) || !safeVoicePin(button, false)) return false;
  for (size_t i = 0; i < 4; ++i) {
    if (pins[i] == leftMotor || pins[i] == rightMotor) return false;
    for (size_t j = i + 1; j < 4; ++j) {
      if (pins[i] == pins[j]) return false;
    }
  }
  return true;
}

}
}

#endif
