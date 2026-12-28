#ifndef SMARTSTICK_MICROPHONE_MANAGER_H
#define SMARTSTICK_MICROPHONE_MANAGER_H

#include <stddef.h>
#include <stdint.h>

namespace smartstick {
namespace audio {

class MicrophoneManager {
 public:
  MicrophoneManager();

  bool begin();
  bool capture(const uint8_t*& audio, size_t& length);

 private:
  static const size_t kWavHeaderBytes = 44;
  static const size_t kSampleRateHz = 16000;
  static const size_t kDurationMs = 1000;
  static const size_t kPcmBytes = kSampleRateHz * kDurationMs * 2 / 1000;

  void writeHeader();

  uint8_t audio_[kWavHeaderBytes + kPcmBytes];
  bool ready_;
  bool captured_;
};

}
}

#endif
