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
  char personId[smartstick::telemetry::kSosPersonIdLength + 1] = {};
  char assignmentId[smartstick::telemetry::kSosPersonIdLength + 1] = {};
  const char assignment[] = "{\"assignedPersonId\":\"0123456789abcdef01234567\",\"assignmentId\":\"aaaaaaaaaaaaaaaaaaaaaaaa\"}";
  assert(smartstick::network::parseAssignedPerson(assignment, std::strlen(assignment), personId, assignmentId));
  assert(std::strcmp(personId, "0123456789abcdef01234567") == 0);
  assert(std::strcmp(assignmentId, "aaaaaaaaaaaaaaaaaaaaaaaa") == 0);
  const char missingAssignment[] = "{\"assignedPersonId\":\"0123456789abcdef01234567\",\"assignmentId\":null}";
  assert(!smartstick::network::parseAssignedPerson(missingAssignment, std::strlen(missingAssignment), personId, assignmentId));
  assert(personId[0] == '\0' && assignmentId[0] == '\0');
  std::strcpy(personId, "0123456789abcdef01234567");
  std::strcpy(assignmentId, "aaaaaaaaaaaaaaaaaaaaaaaa");
  const char invalidAssignment[] = "{\"assignedPersonId\":\"not-a-person\"}";
  assert(!smartstick::network::parseAssignedPerson(invalidAssignment, std::strlen(invalidAssignment), personId, assignmentId));
  assert(personId[0] == '\0' && assignmentId[0] == '\0');
  std::strcpy(personId, "0123456789abcdef01234567");
  std::strcpy(assignmentId, "aaaaaaaaaaaaaaaaaaaaaaaa");
  assert(!smartstick::network::parseAssignedPerson(valid, std::strlen(valid), personId, assignmentId));
  assert(personId[0] == '\0' && assignmentId[0] == '\0');
  std::strcpy(personId, "0123456789abcdef01234567");
  std::strcpy(assignmentId, "aaaaaaaaaaaaaaaaaaaaaaaa");
  assert(!smartstick::network::parseAssignedPerson(nullptr, 0, personId, assignmentId));
  assert(personId[0] == '\0' && assignmentId[0] == '\0');
  std::cout << "Host test SOS potvrde je prošao.\n";
}
