#ifndef SMARTSTICK_PRIVATE_IPV4_H
#define SMARTSTICK_PRIVATE_IPV4_H

#include <stddef.h>
#include <stdint.h>

namespace smartstick {
namespace network {

inline bool isPrivateIpv4Address(const char* address) {
  if (address == nullptr) {
    return false;
  }

  uint8_t octets[4] = {};
  const char* cursor = address;
  for (size_t octetIndex = 0; octetIndex < 4; ++octetIndex) {
    if (*cursor < '0' || *cursor > '9') {
      return false;
    }

    if (*cursor == '0' && cursor[1] >= '0' && cursor[1] <= '9') {
      return false;
    }

    unsigned int value = 0;
    while (*cursor >= '0' && *cursor <= '9') {
      value = value * 10 + static_cast<unsigned int>(*cursor - '0');
      if (value > 255) {
        return false;
      }
      ++cursor;
    }
    octets[octetIndex] = static_cast<uint8_t>(value);

    if (octetIndex < 3) {
      if (*cursor != '.') {
        return false;
      }
      ++cursor;
    } else if (*cursor != '\0') {
      return false;
    }
  }

  return octets[0] == 10 ||
      (octets[0] == 172 && octets[1] >= 16 && octets[1] <= 31) ||
      (octets[0] == 192 && octets[1] == 168);
}

}
}

#endif
