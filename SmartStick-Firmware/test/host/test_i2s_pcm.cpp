#include "audio/I2sPcm.h"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <limits>

int main() {
  const int32_t stereo[] = {
    65536, -131072, std::numeric_limits<int32_t>::min(),
    std::numeric_limits<int32_t>::max()
  };
  int16_t output[2] = {};
  using smartstick::audio::convertI2sStereoToMono;
  assert(convertI2sStereoToMono(stereo, 2, false, output, 2));
  assert(output[0] == 1 && output[1] == -32768);
  assert(convertI2sStereoToMono(stereo, 2, true, output, 2));
  assert(output[0] == -2 && output[1] == 32767);
  assert(!convertI2sStereoToMono(stereo, 2, false, output, 1));
  assert(!convertI2sStereoToMono(nullptr, 2, false, output, 2));
  assert(!convertI2sStereoToMono(stereo, 2, false, nullptr, 2));
  std::cout << "Testovi pretvorbe I2S uzoraka su prošli.\n";
}
