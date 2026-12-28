#ifndef SMARTSTICK_TEST_ESP_RANDOM_H
#define SMARTSTICK_TEST_ESP_RANDOM_H

#include <stddef.h>
#include <stdint.h>

inline uint8_t& testRandomByte() {
  static uint8_t value = 0;
  return value;
}

inline void esp_fill_random(void* buffer, size_t length) {
  uint8_t* bytes = static_cast<uint8_t*>(buffer);
  for (size_t index = 0; index < length; ++index) {
    bytes[index] = testRandomByte()++;
  }
}

inline void resetEspRandomForTests() {
  testRandomByte() = 0;
}

#endif
