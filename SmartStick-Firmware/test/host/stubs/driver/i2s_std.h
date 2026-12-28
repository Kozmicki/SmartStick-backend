#ifndef SMARTSTICK_TEST_I2S_STD_H
#define SMARTSTICK_TEST_I2S_STD_H

#include <stddef.h>
#include <stdint.h>

#include "driver/gpio.h"

typedef int esp_err_t;
constexpr esp_err_t ESP_OK = 0;
constexpr int I2S_NUM_AUTO = -1;
constexpr int I2S_ROLE_MASTER = 0;
constexpr int I2S_DATA_BIT_WIDTH_32BIT = 32;
constexpr int I2S_SLOT_MODE_STEREO = 2;
constexpr int I2S_GPIO_UNUSED = -1;

struct TestI2sChannel;
typedef TestI2sChannel* i2s_chan_handle_t;
struct i2s_chan_config_t { int unused; };
struct i2s_std_clk_config_t { int sampleRate; };
struct i2s_std_slot_config_t { int bits; int mode; };
struct i2s_std_config_t {
  i2s_std_clk_config_t clk_cfg;
  i2s_std_slot_config_t slot_cfg;
  struct { gpio_num_t mclk, bclk, ws, dout, din; } gpio_cfg;
};

#define I2S_CHANNEL_DEFAULT_CONFIG(number, role) { 0 }
#define I2S_STD_CLK_DEFAULT_CONFIG(rate) { rate }
#define I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(bits, mode) { bits, mode }

esp_err_t i2s_new_channel(const i2s_chan_config_t*, i2s_chan_handle_t*, i2s_chan_handle_t*);
esp_err_t i2s_channel_init_std_mode(i2s_chan_handle_t, const i2s_std_config_t*);
esp_err_t i2s_channel_enable(i2s_chan_handle_t);
esp_err_t i2s_channel_disable(i2s_chan_handle_t);
esp_err_t i2s_channel_read(i2s_chan_handle_t, void*, size_t, size_t*, uint32_t);
esp_err_t i2s_del_channel(i2s_chan_handle_t);

#endif
