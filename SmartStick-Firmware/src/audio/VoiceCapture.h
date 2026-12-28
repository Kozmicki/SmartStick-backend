#ifndef SMARTSTICK_VOICE_CAPTURE_H
#define SMARTSTICK_VOICE_CAPTURE_H

#include <stddef.h>
#include <stdint.h>

namespace smartstick {
namespace audio {

enum class VoiceCaptureResult {
  Complete,
  NoSpeech,
  TooLong,
  ReadFailed,
  InvalidBuffer
};

constexpr size_t kVoiceSampleRate = 16000;
constexpr size_t kVoiceFrameSamples = 128;
constexpr size_t kVoiceMaxFrames = 375;
constexpr size_t kVoiceStartFrames = 4;
constexpr size_t kVoiceStartTimeoutFrames = 250;
constexpr size_t kVoiceEndSilenceFrames = 75;
constexpr uint32_t kVoiceAmplitudeThreshold = 500;
constexpr uint32_t kVoiceReadTimeoutMs = 250;
constexpr size_t kVoiceWavHeaderBytes = 44;
constexpr size_t kVoiceWavCapacity =
    kVoiceWavHeaderBytes + kVoiceFrameSamples * kVoiceMaxFrames * sizeof(int16_t);

inline void writeVoiceUint16(uint8_t* output, uint16_t value) {
  output[0] = static_cast<uint8_t>(value);
  output[1] = static_cast<uint8_t>(value >> 8);
}

inline void writeVoiceUint32(uint8_t* output, uint32_t value) {
  output[0] = static_cast<uint8_t>(value);
  output[1] = static_cast<uint8_t>(value >> 8);
  output[2] = static_cast<uint8_t>(value >> 16);
  output[3] = static_cast<uint8_t>(value >> 24);
}

inline void writeVoiceWavHeader(uint8_t* buffer, size_t pcmBytes) {
  const char riff[] = "RIFF";
  const char wave[] = "WAVEfmt ";
  const char data[] = "data";
  for (size_t i = 0; i < 4; ++i) buffer[i] = riff[i];
  writeVoiceUint32(buffer + 4, static_cast<uint32_t>(pcmBytes + 36));
  for (size_t i = 0; i < 8; ++i) buffer[8 + i] = wave[i];
  writeVoiceUint32(buffer + 16, 16);
  writeVoiceUint16(buffer + 20, 1);
  writeVoiceUint16(buffer + 22, 1);
  writeVoiceUint32(buffer + 24, kVoiceSampleRate);
  writeVoiceUint32(buffer + 28, kVoiceSampleRate * 2);
  writeVoiceUint16(buffer + 32, 2);
  writeVoiceUint16(buffer + 34, 16);
  for (size_t i = 0; i < 4; ++i) buffer[36 + i] = data[i];
  writeVoiceUint32(buffer + 40, static_cast<uint32_t>(pcmBytes));
}

inline void clearVoiceBuffer(uint8_t* buffer, size_t capacity) {
  volatile uint8_t* bytes = buffer;
  for (size_t i = 0; i < capacity; ++i) bytes[i] = 0;
}

template <typename Source>
VoiceCaptureResult captureVoice(Source& source, uint8_t* buffer, size_t capacity,
                                size_t& length) {
  length = 0;
  if (buffer == nullptr || capacity < kVoiceWavCapacity) {
    return VoiceCaptureResult::InvalidBuffer;
  }

  size_t consecutiveVoice = 0;
  size_t consecutiveSilence = 0;
  bool speechStarted = false;
  int16_t samples[kVoiceFrameSamples];
  for (size_t frame = 0; frame < kVoiceMaxFrames; ++frame) {
    size_t read = 0;
    if (!source.read(samples, kVoiceFrameSamples, read, kVoiceReadTimeoutMs) ||
        read != kVoiceFrameSamples) {
      clearVoiceBuffer(buffer, kVoiceWavCapacity);
      return VoiceCaptureResult::ReadFailed;
    }

    uint32_t amplitude = 0;
    for (size_t i = 0; i < kVoiceFrameSamples; ++i) {
      const int32_t sample = samples[i];
      amplitude += static_cast<uint32_t>(sample < 0 ? -sample : sample);
      writeVoiceUint16(buffer + kVoiceWavHeaderBytes +
                           (frame * kVoiceFrameSamples + i) * sizeof(int16_t),
                       static_cast<uint16_t>(samples[i]));
    }
    const bool voiced = amplitude / kVoiceFrameSamples >= kVoiceAmplitudeThreshold;
    if (!speechStarted) {
      consecutiveVoice = voiced ? consecutiveVoice + 1 : 0;
      if (consecutiveVoice >= kVoiceStartFrames) speechStarted = true;
      if (!speechStarted && frame + 1 >= kVoiceStartTimeoutFrames) {
        clearVoiceBuffer(buffer, kVoiceWavCapacity);
        return VoiceCaptureResult::NoSpeech;
      }
    } else {
      consecutiveSilence = voiced ? 0 : consecutiveSilence + 1;
      if (consecutiveSilence >= kVoiceEndSilenceFrames) {
        const size_t pcmBytes = (frame + 1) * kVoiceFrameSamples * sizeof(int16_t);
        writeVoiceWavHeader(buffer, pcmBytes);
        length = kVoiceWavHeaderBytes + pcmBytes;
        return VoiceCaptureResult::Complete;
      }
    }
  }
  clearVoiceBuffer(buffer, kVoiceWavCapacity);
  return VoiceCaptureResult::TooLong;
}

}
}

#endif
