#ifndef SMARTSTICK_I2S_PCM_H
#define SMARTSTICK_I2S_PCM_H

#include <stddef.h>
#include <stdint.h>

namespace smartstick {
namespace audio {

inline bool convertI2sStereoToMono(const int32_t* input, size_t frames,
                                  bool rightChannel, int16_t* output,
                                  size_t outputCapacity) {
  if (input == nullptr || output == nullptr || frames > outputCapacity) {
    return false;
  }
  const size_t channel = rightChannel ? 1 : 0;
  for (size_t frame = 0; frame < frames; ++frame) {
    output[frame] = static_cast<int16_t>(input[frame * 2 + channel] / 65536);
  }
  return true;
}

}
}

#endif
