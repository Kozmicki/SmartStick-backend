#include "audio/MicrophoneManager.h"

#include <cassert>
#include <cstdint>
#include <cstring>
#include <iostream>

int main() {
  smartstick::audio::MicrophoneManager microphone;
  assert(microphone.begin());

  const uint8_t* audio = nullptr;
  size_t length = 0;
  assert(microphone.capture(audio, length));
  assert(audio != nullptr);
  assert(length == 32044);
  assert(std::memcmp(audio, "RIFF", 4) == 0);
  assert(std::memcmp(audio + 8, "WAVEfmt ", 8) == 0);
  assert(audio[20] == 1 && audio[21] == 0);
  assert(audio[22] == 1 && audio[23] == 0);
  assert(audio[24] == 0x80 && audio[25] == 0x3e);
  assert(audio[34] == 16 && audio[35] == 0);
  assert(std::memcmp(audio + 36, "data", 4) == 0);
  assert(audio[40] == 0x00 && audio[41] == 0x7d);
  for (size_t index = 44; index < length; ++index) assert(audio[index] == 0);
  assert(!microphone.capture(audio, length));

  std::cout << "Svi testovi simulacije mikrofona su prošli.\n";
  return 0;
}
