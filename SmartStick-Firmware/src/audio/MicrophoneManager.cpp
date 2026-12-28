#include "MicrophoneManager.h"

#include <string.h>

namespace {

void writeUint16(uint8_t* output, uint16_t value) {
  output[0] = static_cast<uint8_t>(value & 0xff);
  output[1] = static_cast<uint8_t>((value >> 8) & 0xff);
}

void writeUint32(uint8_t* output, uint32_t value) {
  output[0] = static_cast<uint8_t>(value & 0xff);
  output[1] = static_cast<uint8_t>((value >> 8) & 0xff);
  output[2] = static_cast<uint8_t>((value >> 16) & 0xff);
  output[3] = static_cast<uint8_t>((value >> 24) & 0xff);
}

}

namespace smartstick {
namespace audio {

MicrophoneManager::MicrophoneManager() : ready_(false), captured_(false) {}

bool MicrophoneManager::begin() {
  ready_ = true;
  captured_ = false;
  return true;
}

bool MicrophoneManager::capture(const uint8_t*& audio, size_t& length) {
  if (!ready_ || captured_) return false;

  writeHeader();
  memset(audio_ + kWavHeaderBytes, 0, kPcmBytes);
  captured_ = true;
  audio = audio_;
  length = sizeof(audio_);
  return true;
}

void MicrophoneManager::writeHeader() {
  memcpy(audio_, "RIFF", 4);
  writeUint32(audio_ + 4, static_cast<uint32_t>(sizeof(audio_) - 8));
  memcpy(audio_ + 8, "WAVEfmt ", 8);
  writeUint32(audio_ + 16, 16);
  writeUint16(audio_ + 20, 1);
  writeUint16(audio_ + 22, 1);
  writeUint32(audio_ + 24, kSampleRateHz);
  writeUint32(audio_ + 28, kSampleRateHz * 2);
  writeUint16(audio_ + 32, 2);
  writeUint16(audio_ + 34, 16);
  memcpy(audio_ + 36, "data", 4);
  writeUint32(audio_ + 40, kPcmBytes);
}

}
}
