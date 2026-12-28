#ifndef SMARTSTICK_I2S_MICROPHONE_H
#define SMARTSTICK_I2S_MICROPHONE_H

#include <stddef.h>
#include <stdint.h>

#include "driver/i2s_std.h"
#include "audio/VoiceCapture.h"

namespace smartstick {
namespace audio {

class I2sMicrophone {
 public:
  I2sMicrophone();
  ~I2sMicrophone();
  I2sMicrophone(const I2sMicrophone&) = delete;
  I2sMicrophone& operator=(const I2sMicrophone&) = delete;

  bool begin(int clockPin, int wordSelectPin, int dataPin, bool rightChannel);
  bool read(int16_t* samples, size_t capacity, size_t& samplesRead,
            uint32_t timeoutMs);
  VoiceCaptureResult record(uint8_t* buffer, size_t capacity, size_t& length);
  bool close();

 private:
  i2s_chan_handle_t channel_;
  bool enabled_;
  bool rightChannel_;
};

}
}

#endif
