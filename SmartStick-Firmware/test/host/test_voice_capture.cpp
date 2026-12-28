#include "audio/VoiceCapture.h"

#include <cassert>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <vector>

namespace {

class Source {
 public:
  size_t frame = 0;
  size_t voiceStart = 0;
  size_t voiceEnd = 0;
  size_t failAt = static_cast<size_t>(-1);
  size_t shortAt = static_cast<size_t>(-1);

  bool read(int16_t* samples, size_t capacity, size_t& samplesRead, uint32_t) {
    if (frame == failAt) return false;
    samplesRead = frame == shortAt ? capacity - 1 : capacity;
    const int16_t value = frame >= voiceStart && frame < voiceEnd ? 1200 : 0;
    for (size_t i = 0; i < samplesRead; ++i) samples[i] = value;
    ++frame;
    return true;
  }
};

uint32_t readUint32(const uint8_t* input) {
  return static_cast<uint32_t>(input[0]) |
      static_cast<uint32_t>(input[1]) << 8 |
      static_cast<uint32_t>(input[2]) << 16 |
      static_cast<uint32_t>(input[3]) << 24;
}

}

int main() {
  using namespace smartstick::audio;
  std::vector<uint8_t> buffer(kVoiceWavCapacity);
  size_t length = 999;
  Source silence;
  assert(captureVoice(silence, buffer.data(), buffer.size(), length) ==
         VoiceCaptureResult::NoSpeech);
  assert(length == 0 && silence.frame == 250);
  Source briefNoise;
  briefNoise.voiceStart = 5;
  briefNoise.voiceEnd = 8;
  assert(captureVoice(briefNoise, buffer.data(), buffer.size(), length) ==
         VoiceCaptureResult::NoSpeech);
  assert(length == 0);

  Source speech;
  speech.voiceStart = 5;
  speech.voiceEnd = 55;
  assert(captureVoice(speech, buffer.data(), buffer.size(), length) ==
         VoiceCaptureResult::Complete);
  assert(speech.frame == 130);
  assert(length == 44 + 130 * 128 * 2);
  assert(std::memcmp(buffer.data(), "RIFF", 4) == 0);
  assert(std::memcmp(buffer.data() + 8, "WAVEfmt ", 8) == 0);
  assert(std::memcmp(buffer.data() + 36, "data", 4) == 0);
  assert(readUint32(buffer.data() + 4) == length - 8);
  assert(readUint32(buffer.data() + 24) == 16000);
  assert(readUint32(buffer.data() + 40) == length - 44);
  assert(buffer[44] == 0 && buffer[44 + 5 * 256] == 0xb0);

  Source lastStart;
  lastStart.voiceStart = 246;
  lastStart.voiceEnd = 260;
  assert(captureVoice(lastStart, buffer.data(), buffer.size(), length) ==
         VoiceCaptureResult::Complete);
  Source lateStart;
  lateStart.voiceStart = 247;
  lateStart.voiceEnd = 260;
  assert(captureVoice(lateStart, buffer.data(), buffer.size(), length) ==
         VoiceCaptureResult::NoSpeech);
  assert(length == 0);

  Source longestComplete;
  longestComplete.voiceEnd = 300;
  assert(captureVoice(longestComplete, buffer.data(), buffer.size(), length) ==
         VoiceCaptureResult::Complete);
  assert(length == kVoiceWavCapacity);

  Source continuous;
  continuous.voiceEnd = kVoiceMaxFrames;
  assert(captureVoice(continuous, buffer.data(), buffer.size(), length) ==
         VoiceCaptureResult::TooLong);
  assert(length == 0);
  for (uint8_t byte : buffer) assert(byte == 0);

  Source failed;
  failed.voiceEnd = 3;
  failed.failAt = 3;
  assert(captureVoice(failed, buffer.data(), buffer.size(), length) ==
         VoiceCaptureResult::ReadFailed);
  assert(length == 0);
  for (uint8_t byte : buffer) assert(byte == 0);
  Source shortRead;
  shortRead.shortAt = 1;
  assert(captureVoice(shortRead, buffer.data(), buffer.size(), length) ==
         VoiceCaptureResult::ReadFailed);
  assert(length == 0);
  Source unused;
  assert(captureVoice(unused, buffer.data(), buffer.size() - 1, length) ==
         VoiceCaptureResult::InvalidBuffer);
  assert(length == 0 && unused.frame == 0);
  Source retry;
  retry.voiceEnd = 4;
  assert(captureVoice(retry, buffer.data(), buffer.size(), length) ==
         VoiceCaptureResult::Complete);
  assert(length > 44);
  clearVoiceBuffer(buffer.data(), buffer.size());
  for (uint8_t byte : buffer) assert(byte == 0);
  std::cout << "Testovi ograničenog snimanja govora su prošli.\n";
}
