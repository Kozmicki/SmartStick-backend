#ifndef SMARTSTICK_VOICE_COMMAND_H
#define SMARTSTICK_VOICE_COMMAND_H

#include "audio/VoiceCapture.h"

namespace smartstick {
namespace audio {

enum class VoiceCommandResult {
  Complete,
  NoSpeech,
  TooLong,
  ReadFailed,
  InvalidBuffer,
  SendFailed
};

template <typename Microphone, typename Backend>
VoiceCommandResult runVoiceCommand(Microphone& microphone, Backend& backend,
                                   uint8_t* audio, size_t capacity) {
  if (audio == nullptr || capacity < kVoiceWavCapacity) {
    return VoiceCommandResult::InvalidBuffer;
  }
  size_t length = 0;
  const VoiceCaptureResult captured = microphone.record(audio, capacity, length);
  VoiceCommandResult result = VoiceCommandResult::ReadFailed;
  if (captured == VoiceCaptureResult::Complete) {
    result = length >= kVoiceWavHeaderBytes && length <= capacity &&
                     backend.sendVoiceCommand(audio, length)
        ? VoiceCommandResult::Complete
        : VoiceCommandResult::SendFailed;
  } else if (captured == VoiceCaptureResult::NoSpeech) {
    result = VoiceCommandResult::NoSpeech;
  } else if (captured == VoiceCaptureResult::TooLong) {
    result = VoiceCommandResult::TooLong;
  } else if (captured == VoiceCaptureResult::InvalidBuffer) {
    result = VoiceCommandResult::InvalidBuffer;
  }
  clearVoiceBuffer(audio, kVoiceWavCapacity);
  return result;
}

}
}

#endif
