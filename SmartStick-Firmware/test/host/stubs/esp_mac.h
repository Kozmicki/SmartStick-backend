#ifndef SMARTSTICK_TEST_ESP_MAC_H
#define SMARTSTICK_TEST_ESP_MAC_H

#include <stdint.h>
#include <string.h>

typedef int esp_err_t;

enum {
  ESP_OK = 0,
  ESP_FAIL = -1
};

typedef enum {
  ESP_MAC_WIFI_STA = 0
} esp_mac_type_t;

inline uint8_t* testMacAddress() {
  static uint8_t address[6] = {0x24, 0x6F, 0x28, 0x11, 0x22, 0x33};
  return address;
}

inline esp_err_t esp_read_mac(uint8_t* mac, esp_mac_type_t type) {
  if (mac == nullptr || type != ESP_MAC_WIFI_STA) {
    return ESP_FAIL;
  }
  memcpy(mac, testMacAddress(), 6);
  return ESP_OK;
}

#endif
