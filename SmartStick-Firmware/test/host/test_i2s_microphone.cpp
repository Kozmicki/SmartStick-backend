#include "audio/I2sMicrophone.h"
#include "audio/VoiceCommand.h"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <vector>

struct TestI2sChannel {};

namespace {
TestI2sChannel channel;
int enables = 0;
int disables = 0;
int deletions = 0;
int reads = 0;
int failReadAt = -1;
int disableFailures = 0;
bool running = false;
bool failEnable = false;
int errors = 0;
int voicedReads = 4;
}

esp_err_t i2s_new_channel(const i2s_chan_config_t*, i2s_chan_handle_t*, i2s_chan_handle_t* rx) {
  *rx = &channel;
  return ESP_OK;
}
esp_err_t i2s_channel_init_std_mode(i2s_chan_handle_t, const i2s_std_config_t* config) {
  assert(config->clk_cfg.sampleRate == 16000);
  assert(config->slot_cfg.bits == 32 && config->slot_cfg.mode == 2);
  assert(config->gpio_cfg.bclk == 18 && config->gpio_cfg.ws == 19 && config->gpio_cfg.din == 34);
  return ESP_OK;
}
esp_err_t i2s_channel_enable(i2s_chan_handle_t) {
  assert(!running);
  if (failEnable) return 1;
  running = true;
  reads = 0;
  ++enables;
  return ESP_OK;
}
esp_err_t i2s_channel_disable(i2s_chan_handle_t) {
  assert(running);
  ++disables;
  if (disableFailures > 0) {
    --disableFailures;
    return 1;
  }
  running = false;
  return ESP_OK;
}
esp_err_t i2s_channel_read(i2s_chan_handle_t, void* output, size_t size, size_t* bytesRead, uint32_t) {
  assert(running && size == 256 * sizeof(int32_t));
  if (reads++ == failReadAt) return 1;
  int32_t* stereo = static_cast<int32_t*>(output);
  for (size_t frame = 0; frame < 128; ++frame) {
    stereo[frame * 2] = reads <= voicedReads ? 1200 * 65536 : 0;
    stereo[frame * 2 + 1] = 0;
  }
  *bytesRead = size;
  return ESP_OK;
}
esp_err_t i2s_del_channel(i2s_chan_handle_t) {
  assert(!running);
  ++deletions;
  return ESP_OK;
}

namespace smartstick { namespace logging {
void error(const char*) { ++errors; }
}}

struct Backend {
  bool accept = true;
  int calls = 0;
  bool sendVoiceCommand(const uint8_t* bytes, size_t length) {
    ++calls;
    assert(length > 44 && bytes[0] == 'R' && bytes[1] == 'I');
    return accept;
  }
};

int main() {
  using namespace smartstick::audio;
  I2sMicrophone microphone;
  assert(!microphone.begin(-1, 19, 34, false));
  assert(microphone.begin(18, 19, 34, false));
  assert(enables == 0 && !running);
  std::vector<uint8_t> audio(kVoiceWavCapacity, 0xff);
  size_t length = 99;
  assert(microphone.record(audio.data(), audio.size() - 1, length) ==
         VoiceCaptureResult::InvalidBuffer);
  assert(length == 0 && enables == 0);
  int16_t samples[128] = {};
  size_t samplesRead = 7;
  assert(!microphone.read(samples, 128, samplesRead, 250));
  assert(samplesRead == 0 && enables == 0);
  failEnable = true;
  assert(microphone.record(audio.data(), audio.size(), length) ==
         VoiceCaptureResult::ReadFailed);
  assert(length == 0 && enables == 0 && !running);
  failEnable = false;

  assert(microphone.record(audio.data(), audio.size(), length) ==
         VoiceCaptureResult::Complete);
  assert(length > 44 && enables == 1 && disables == 1 && !running);
  assert(microphone.record(audio.data(), audio.size(), length) ==
         VoiceCaptureResult::Complete);
  assert(enables == 2 && disables == 2 && !running);

  Backend backend;
  assert(runVoiceCommand(microphone, backend, audio.data(), audio.size()) ==
         VoiceCommandResult::Complete);
  assert(backend.calls == 1 && !running);
  for (uint8_t byte : audio) assert(byte == 0);
  backend.accept = false;
  assert(runVoiceCommand(microphone, backend, audio.data(), audio.size()) ==
         VoiceCommandResult::SendFailed);
  assert(backend.calls == 2 && !running);
  for (uint8_t byte : audio) assert(byte == 0);
  voicedReads = 0;
  assert(runVoiceCommand(microphone, backend, audio.data(), audio.size()) ==
         VoiceCommandResult::NoSpeech);
  assert(backend.calls == 2 && !running);
  voicedReads = 4;

  failReadAt = 3;
  assert(runVoiceCommand(microphone, backend, audio.data(), audio.size()) ==
         VoiceCommandResult::ReadFailed);
  assert(backend.calls == 2 && !running);
  for (uint8_t byte : audio) assert(byte == 0);
  failReadAt = -1;

  disableFailures = 1;
  assert(microphone.record(audio.data(), audio.size(), length) ==
         VoiceCaptureResult::ReadFailed);
  assert(length == 0 && !running && deletions == 1);
  for (uint8_t byte : audio) assert(byte == 0);
  assert(errors >= 3);
  std::cout << "Testovi I2S snimanja i zaustavljanja mikrofona su prošli.\n";
}
