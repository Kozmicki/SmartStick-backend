#include "audio/I2sMicrophone.h"

#include "audio/I2sPcm.h"
#include "driver/gpio.h"
#include "utils/Logger.h"

namespace {

bool safePin(int pin, bool output) {
  if (pin < 0 || pin > 39 ||
      !(output ? GPIO_IS_VALID_OUTPUT_GPIO(pin) : GPIO_IS_VALID_GPIO(pin))) {
    return false;
  }
  switch (pin) {
    case 0:
    case 1:
    case 2:
    case 3:
    case 5:
    case 6:
    case 7:
    case 8:
    case 9:
    case 10:
    case 11:
    case 12:
    case 15:
      return false;
    default:
      return true;
  }
}

}

namespace smartstick {
namespace audio {

I2sMicrophone::I2sMicrophone()
    : channel_(nullptr), enabled_(false), rightChannel_(false) {}

I2sMicrophone::~I2sMicrophone() {
  close();
}

bool I2sMicrophone::begin(int clockPin, int wordSelectPin, int dataPin,
                          bool rightChannel) {
  if (channel_ != nullptr || !safePin(clockPin, true) ||
      !safePin(wordSelectPin, true) || !safePin(dataPin, false) ||
      clockPin == wordSelectPin || clockPin == dataPin ||
      wordSelectPin == dataPin) {
    logging::error("I2S mikrofon nije pokrenut: GPIO konfiguracija nije valjana.");
    return false;
  }

  i2s_chan_config_t channelConfig = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
  if (i2s_new_channel(&channelConfig, nullptr, &channel_) != ESP_OK) {
    logging::error("I2S kanal mikrofona nije moguće stvoriti.");
    return false;
  }

  i2s_std_clk_config_t clockConfig = I2S_STD_CLK_DEFAULT_CONFIG(16000);
  i2s_std_slot_config_t slotConfig =
      I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO);
  i2s_std_config_t standardConfig = {};
  standardConfig.clk_cfg = clockConfig;
  standardConfig.slot_cfg = slotConfig;
  standardConfig.gpio_cfg.mclk = I2S_GPIO_UNUSED;
  standardConfig.gpio_cfg.bclk = static_cast<gpio_num_t>(clockPin);
  standardConfig.gpio_cfg.ws = static_cast<gpio_num_t>(wordSelectPin);
  standardConfig.gpio_cfg.dout = I2S_GPIO_UNUSED;
  standardConfig.gpio_cfg.din = static_cast<gpio_num_t>(dataPin);
  if (i2s_channel_init_std_mode(channel_, &standardConfig) != ESP_OK) {
    logging::error("I2S mikrofon nije moguće konfigurirati.");
    close();
    return false;
  }
  rightChannel_ = rightChannel;
  return true;
}

bool I2sMicrophone::read(int16_t* samples, size_t capacity, size_t& samplesRead,
                         uint32_t timeoutMs) {
  samplesRead = 0;
  if (!enabled_ || samples == nullptr || capacity == 0 || timeoutMs == 0) {
    logging::error("Čitanje I2S mikrofona nema valjane ulazne podatke.");
    return false;
  }

  int32_t stereo[256];
  const size_t frames = capacity < 128 ? capacity : 128;
  size_t bytesRead = 0;
  if (i2s_channel_read(channel_, stereo, frames * 2 * sizeof(int32_t),
                       &bytesRead, timeoutMs) != ESP_OK ||
      bytesRead != frames * 2 * sizeof(int32_t) ||
      !convertI2sStereoToMono(stereo, frames, rightChannel_, samples, capacity)) {
    logging::error("Čitanje I2S mikrofona nije uspjelo ili je nepotpuno.");
    return false;
  }
  samplesRead = frames;
  return true;
}

VoiceCaptureResult I2sMicrophone::record(uint8_t* buffer, size_t capacity,
                                         size_t& length) {
  length = 0;
  if (buffer == nullptr || capacity < kVoiceWavCapacity) {
    return VoiceCaptureResult::InvalidBuffer;
  }
  if (channel_ == nullptr || enabled_ || i2s_channel_enable(channel_) != ESP_OK) {
    logging::error("Snimanje nije moguće započeti: I2S kanal nije spreman.");
    return VoiceCaptureResult::ReadFailed;
  }
  enabled_ = true;
  const VoiceCaptureResult result = captureVoice(*this, buffer, capacity, length);
  if (i2s_channel_disable(channel_) != ESP_OK) {
    logging::error("I2S kanal nije moguće zaustaviti nakon snimanja.");
    clearVoiceBuffer(buffer, kVoiceWavCapacity);
    length = 0;
    close();
    return VoiceCaptureResult::ReadFailed;
  }
  enabled_ = false;
  return result;
}

bool I2sMicrophone::close() {
  if (channel_ == nullptr) return true;
  if (enabled_) {
    if (i2s_channel_disable(channel_) != ESP_OK) {
      logging::error("I2S kanal mikrofona nije moguće zaustaviti.");
      return false;
    }
    enabled_ = false;
  }
  if (i2s_del_channel(channel_) != ESP_OK) {
    logging::error("I2S kanal mikrofona nije moguće osloboditi.");
    return false;
  }
  channel_ = nullptr;
  return true;
}

}
}
