#include "network/SosResponse.h"

#include <cassert>
#include <cstring>
#include <iostream>

int main() {
  using smartstick::network::parseSosResponse;
  using smartstick::network::SosResponse;
  const char valid[] = "{\"received\":true,\"alertsReceived\":1,\"alertsWithRecipients\":1}\n";
  assert(parseSosResponse(valid, std::strlen(valid)) == SosResponse::Stored);
  const char rejected[] = "{\"received\":false,\"alertsReceived\":1,\"alertsWithRecipients\":1}";
  assert(parseSosResponse(rejected, std::strlen(rejected)) == SosResponse::Invalid);
  const char wrongCount[] = "{\"received\":true,\"alertsReceived\":0,\"alertsWithRecipients\":1}";
  assert(parseSosResponse(wrongCount, std::strlen(wrongCount)) == SosResponse::Invalid);
  const char noRecipients[] = "{\"received\":true,\"alertsReceived\":1,\"alertsWithRecipients\":0}";
  assert(parseSosResponse(noRecipients, std::strlen(noRecipients)) == SosResponse::NoRecipients);
  const char oldBackend[] = "{\"received\":true,\"alertsReceived\":1}";
  assert(parseSosResponse(oldBackend, std::strlen(oldBackend)) == SosResponse::Invalid);
  const char missing[] = "{\"received\":true}";
  assert(parseSosResponse(missing, std::strlen(missing)) == SosResponse::Invalid);
  const char garbage[] = "{\"received\":true,\"alertsReceived\":1,\"alertsWithRecipients\":1}x";
  assert(parseSosResponse(garbage, std::strlen(garbage)) == SosResponse::Invalid);
  const char embeddedNull[] = "{\"received\":true,\"alertsReceived\":1,\"alertsWithRecipients\":1}\0x";
  assert(parseSosResponse(embeddedNull, sizeof(embeddedNull) - 1) == SosResponse::Invalid);
  assert(parseSosResponse(nullptr, 0) == SosResponse::Invalid);
  std::cout << "Host test SOS potvrde je prošao.\n";
}
