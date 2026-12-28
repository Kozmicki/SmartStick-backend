#include "MotorOutput.h"

#include "driver/ledc.h"

#include "esp_err.h"

#include "config.h"
#include "utils/Logger.h"

namespace {

bool isSafeOutputPin(int pin) {
  if (pin < 0 || pin > 33) {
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
namespace motors {

PwmMotorOutput::PwmMotorOutput(int leftPin, int rightPin)
    : leftPin_(leftPin), rightPin_(rightPin), configured_(false) {}

bool PwmMotorOutput::begin() {
  if (!isSafeOutputPin(leftPin_) || !isSafeOutputPin(rightPin_) ||
      leftPin_ == rightPin_) {
    logging::error(
        "PWM motora nije pokrenut: odaberite dva različita i sigurna GPIO izlaza.");
    return false;
  }

  ledc_timer_config_t timer = {};
  timer.speed_mode = LEDC_LOW_SPEED_MODE;
  timer.duty_resolution =
      static_cast<ledc_timer_bit_t>(config::kVibrationPwmResolutionBits);
  timer.timer_num = LEDC_TIMER_0;
  timer.freq_hz = config::kVibrationPwmFrequencyHz;
  timer.clk_cfg = LEDC_AUTO_CLK;
  if (ledc_timer_config(&timer) != ESP_OK) {
    logging::error("PWM lijevog vibro motora nije moguće pokrenuti.");
    return false;
  }

  ledc_channel_config_t leftChannel = {};
  leftChannel.gpio_num = leftPin_;
  leftChannel.speed_mode = LEDC_LOW_SPEED_MODE;
  leftChannel.channel = LEDC_CHANNEL_0;
  leftChannel.intr_type = LEDC_INTR_DISABLE;
  leftChannel.timer_sel = LEDC_TIMER_0;
  leftChannel.duty = 0;
  leftChannel.hpoint = 0;
  if (ledc_channel_config(&leftChannel) != ESP_OK) {
    logging::error("PWM lijevog vibro motora nije moguće pokrenuti.");
    return false;
  }

  ledc_channel_config_t rightChannel = leftChannel;
  rightChannel.gpio_num = rightPin_;
  rightChannel.channel = LEDC_CHANNEL_1;
  if (ledc_channel_config(&rightChannel) != ESP_OK) {
    ledc_stop(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, 0);
    logging::error("PWM desnog vibro motora nije moguće pokrenuti.");
    return false;
  }

  configured_ = true;
  if (!write(0, 0)) {
    configured_ = false;
    ledc_stop(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, 0);
    ledc_stop(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1, 0);
    return false;
  }
  logging::info("PWM izlazi vibro motora su spremni.");
  return true;
}

bool PwmMotorOutput::write(uint8_t leftDuty, uint8_t rightDuty) {
  if (!configured_) {
    return false;
  }

  const bool leftSet =
      ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, leftDuty) == ESP_OK &&
      ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0) == ESP_OK;
  const bool rightSet =
      ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1, rightDuty) == ESP_OK &&
      ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1) == ESP_OK;
  if (!leftSet || !rightSet) {
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, 0);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1, 0);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1);
    logging::error("PWM upis nije uspio; oba vibro motora su zaustavljena.");
    return false;
  }
  return true;
}

}
}
