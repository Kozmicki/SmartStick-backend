#include "network/SosResponse.h"

#include <cassert>
#include <cstring>
#include <iostream>

int main() {
  using smartstick::network::validSosResponse;
  const char valid[] = "{\"received\":true,\"alertsReceived\":1}\n";
  assert(validSosResponse(valid, std::strlen(valid)));
  const char rejected[] = "{\"received\":false,\"alertsReceived\":1}";
  assert(!validSosResponse(rejected, std::strlen(rejected)));
  const char wrongCount[] = "{\"received\":true,\"alertsReceived\":0}";
  assert(!validSosResponse(wrongCount, std::strlen(wrongCount)));
  const char missing[] = "{\"received\":true}";
  assert(!validSosResponse(missing, std::strlen(missing)));
  const char garbage[] = "{\"received\":true,\"alertsReceived\":1}x";
  assert(!validSosResponse(garbage, std::strlen(garbage)));
  const char embeddedNull[] = "{\"received\":true,\"alertsReceived\":1}\0x";
  assert(!validSosResponse(embeddedNull, sizeof(embeddedNull) - 1));
  assert(!validSosResponse(nullptr, 0));
  std::cout << "Host test SOS potvrde je prošao.\n";
}
