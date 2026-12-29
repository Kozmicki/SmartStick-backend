#include "telemetry/SosQueue.h"
#include "telemetry/SosQueueDiagnostics.h"
#include "telemetry/SosRetrySchedule.h"
#include "network/BackendCheckSchedule.h"

#include <cassert>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

namespace {

using namespace smartstick::telemetry;

struct FakeStorage {
  SosQueueData data = {};
  bool exists = false;
  bool failLoad = false;
  bool failSave = false;
  bool saveDespiteFailure = false;

  SosStorageLoad load(SosQueueData& result) {
    if (failLoad) return SosStorageLoad::Error;
    if (!exists) return SosStorageLoad::Missing;
    result = data;
    return SosStorageLoad::Loaded;
  }

  bool save(const SosQueueData& value) {
    if (!failSave || saveDespiteFailure) {
      data = value;
      exists = true;
    }
    return !failSave;
  }
};

struct FakeSender {
  SosDelivery result = SosDelivery::Stored;
  std::vector<std::string> ids;
  std::vector<std::string> people;

  SosDelivery sendSos(const char* id, const char* personId, const char*) {
    ids.emplace_back(id);
    people.emplace_back(personId);
    return result;
  }
};

struct FakeLogger {
  std::vector<std::string> errors;
  std::vector<std::string> warnings;
  std::vector<std::string> infos;

  void error(const char* message) { errors.emplace_back(message); }
  void warning(const char* message) { warnings.emplace_back(message); }
  void info(const char* message) { infos.emplace_back(message); }
};

}

int main() {
  FakeStorage storage;
  FakeSender sender;
  SosQueue<FakeStorage> queue(storage);
  assert(queue.headState() == SosHeadState::Unavailable);
  assert(queue.begin());
  assert(queue.count() == 0);
  assert(queue.headState() == SosHeadState::Empty);
  assert(queue.send(true, sender) == SosSendResult::NothingToSend);
  const char personA[] = "0123456789abcdef01234567";
  const char personB[] = "fedcba9876543210fedcba98";
  const char assignmentA[] = "aaaaaaaaaaaaaaaaaaaaaaaa";
  const char assignmentB[] = "bbbbbbbbbbbbbbbbbbbbbbbb";
  assert(queue.setPerson(personA, assignmentA));
  assert(queue.enqueue() == SosEnqueueResult::Saved);
  assert(queue.enqueue() == SosEnqueueResult::Saved);
  assert(queue.headState() == SosHeadState::Pending);
  assert(queue.send(false, sender) == SosSendResult::NothingToSend);
  assert(sender.ids.empty());

  SosQueue<FakeStorage> afterRestart(storage);
  assert(afterRestart.begin());
  assert(afterRestart.count() == 2);
  sender.result = SosDelivery::NoRecipients;
  assert(afterRestart.send(true, sender) == SosSendResult::NoRecipients);
  assert(afterRestart.count() == 2);
  assert(afterRestart.headState() == SosHeadState::Pending);
  sender.result = SosDelivery::Failed;
  assert(afterRestart.send(true, sender) == SosSendResult::SendFailed);
  assert(afterRestart.count() == 2);
  sender.result = SosDelivery::Stored;
  assert(afterRestart.send(true, sender) == SosSendResult::Sent);
  assert(sender.ids[0] == sender.ids[1]);
  assert(sender.ids[1] == sender.ids[2]);
  assert(sender.ids[0] == "sos-0000000000000001");
  assert(sender.people[0] == personA);
  assert(afterRestart.send(true, sender) == SosSendResult::Sent);
  assert(sender.ids[3] == "sos-0000000000000002");
  assert(afterRestart.count() == 0);

  for (size_t index = 0; index < kMaxPendingSosEvents; ++index) {
    assert(afterRestart.enqueue() == SosEnqueueResult::Saved);
  }
  const SosQueueData full = storage.data;
  assert(afterRestart.enqueue() == SosEnqueueResult::Full);
  assert(std::memcmp(&full, &storage.data, sizeof(full)) == 0);

  storage.failSave = true;
  assert(afterRestart.send(true, sender) == SosSendResult::StorageFailed);
  const std::string retried = sender.ids.back();
  assert(!afterRestart.ready());
  assert(afterRestart.headState() == SosHeadState::Unavailable);
  assert(afterRestart.enqueue() == SosEnqueueResult::Unavailable);
  assert(afterRestart.send(true, sender) == SosSendResult::StorageFailed);
  storage.failSave = false;
  SosQueue<FakeStorage> afterStorageFailure(storage);
  assert(afterStorageFailure.begin());
  assert(afterStorageFailure.count() == kMaxPendingSosEvents);
  assert(afterStorageFailure.send(true, sender) == SosSendResult::Sent);
  assert(sender.ids.back() == retried);

  storage.failSave = true;
  assert(afterStorageFailure.enqueue() == SosEnqueueResult::Unavailable);
  assert(!afterStorageFailure.ready());
  storage.failSave = false;
  storage.failLoad = true;
  SosQueue<FakeStorage> unavailable(storage);
  assert(!unavailable.begin());
  assert(unavailable.enqueue() == SosEnqueueResult::Unavailable);
  storage.failLoad = false;
  storage.data.version = 3;
  assert(!unavailable.begin());
  storage.data.version = 2;
  storage.data.count = kMaxPendingSosEvents + 1;
  assert(!unavailable.begin());
  storage.data = full;
  std::memcpy(storage.data.events[1].id, storage.data.events[0].id, kSosIdBytes);
  assert(!unavailable.begin());

  FakeStorage exhaustedStorage;
  exhaustedStorage.exists = true;
  exhaustedStorage.data.version = 2;
  std::memset(exhaustedStorage.data.lastId, 0xff, kSosIdBytes);
  SosQueue<FakeStorage> exhaustedQueue(exhaustedStorage);
  assert(exhaustedQueue.begin());
  assert(exhaustedQueue.enqueue() == SosEnqueueResult::IdExhausted);
  assert(exhaustedQueue.count() == 0);

  FakeStorage uncertainStorage;
  SosQueue<FakeStorage> uncertain(uncertainStorage);
  assert(uncertain.begin());
  assert(uncertain.setPerson(personA, assignmentA));
  uncertainStorage.failSave = true;
  uncertainStorage.saveDespiteFailure = true;
  assert(uncertain.enqueue() == SosEnqueueResult::Unavailable);
  uncertainStorage.failSave = false;
  SosQueue<FakeStorage> afterUncertainSave(uncertainStorage);
  assert(afterUncertainSave.begin());
  assert(afterUncertainSave.count() == 1);
  assert(afterUncertainSave.send(true, sender) == SosSendResult::Sent);
  assert(afterUncertainSave.enqueue() == SosEnqueueResult::Saved);
  assert(afterUncertainSave.send(true, sender) == SosSendResult::Sent);
  assert(sender.ids.back() == "sos-0000000000000002");

  FakeStorage reassignedStorage;
  SosQueue<FakeStorage> reassigned(reassignedStorage);
  assert(reassigned.begin());
  assert(reassigned.setPerson(personA, assignmentA));
  assert(reassigned.enqueue() == SosEnqueueResult::Saved);
  assert(reassigned.setPerson(personB, assignmentB));
  assert(reassigned.headState() == SosHeadState::AssignmentMismatch);
  const size_t beforeBlocked = sender.ids.size();
  assert(!sosRetryDue(reassigned.headState(), 6000, 1000, 5000, true));
  assert(!sosRetryDue(reassigned.headState(), 6000, 1000, 5000, false));
  const SosSendResult locallyBlocked = reassigned.send(true, sender);
  assert(locallyBlocked == SosSendResult::AssignmentMismatch);
  assert(sender.ids.size() == beforeBlocked);
  bool backendCheckAttempted = true;
  smartstick::network::updateBackendCheckAfterSos(locallyBlocked, backendCheckAttempted);
  assert(!smartstick::network::backendCheckDue(6000, 1000, 30000, backendCheckAttempted));
  assert(!smartstick::network::backendCheckDue(30999, 1000, 30000, backendCheckAttempted));
  assert(smartstick::network::backendCheckDue(31000, 1000, 30000, backendCheckAttempted));
  SosQueue<FakeStorage> reassignedRestart(reassignedStorage);
  assert(reassignedRestart.begin());
  assert(reassignedRestart.send(true, sender) == SosSendResult::AssignmentMismatch);
  assert(reassignedRestart.setPerson(personA, assignmentB));
  assert(reassignedRestart.send(true, sender) == SosSendResult::AssignmentMismatch);
  assert(reassignedRestart.setPerson(personA, assignmentA));
  assert(sosRetryDue(reassignedRestart.headState(), 6000, 1000, 5000, true));
  assert(!sosRetryDue(reassignedRestart.headState(), 5999, 1000, 5000, true));
  assert(sosRetryDue(reassignedRestart.headState(), 1001, 1000, 5000, false));
  sender.result = SosDelivery::AssignmentMismatch;
  const SosQueueData beforeServerMismatch = reassignedStorage.data;
  const size_t beforeServerAttempt = sender.ids.size();
  const SosSendResult serverMismatch = reassignedRestart.send(true, sender);
  assert(serverMismatch == SosSendResult::ServerAssignmentMismatch);
  assert(sender.ids.size() == beforeServerAttempt + 1);
  assert(std::memcmp(&beforeServerMismatch, &reassignedStorage.data, sizeof(beforeServerMismatch)) == 0);
  smartstick::network::updateBackendCheckAfterSos(serverMismatch, backendCheckAttempted);
  assert(smartstick::network::backendCheckDue(6000, 1000, 30000, backendCheckAttempted));
  assert(reassignedRestart.count() == 1);
  sender.result = SosDelivery::Stored;
  assert(reassignedRestart.send(true, sender) == SosSendResult::Sent);
  assert(sender.people.back() == personA);

  FakeStorage unboundStorage;
  SosQueue<FakeStorage> unbound(unboundStorage);
  assert(unbound.begin());
  assert(unbound.enqueue() == SosEnqueueResult::SavedUnbound);
  assert(unbound.headState() == SosHeadState::Unbound);
  assert(unbound.setPerson(personA, assignmentA));
  assert(unbound.send(true, sender) == SosSendResult::Unbound);
  assert(unbound.count() == 1);
  assert(!sosRetryDue(unbound.headState(), 6000, 1000, 5000, false));
  backendCheckAttempted = true;
  smartstick::network::updateBackendCheckAfterSos(SosSendResult::Unbound, backendCheckAttempted);
  assert(!smartstick::network::backendCheckDue(6000, 1000, 30000, backendCheckAttempted));
  assert(!smartstick::network::backendCheckDue(19998, UINT32_MAX - 10000U, 30000, backendCheckAttempted));
  assert(smartstick::network::backendCheckDue(19999, UINT32_MAX - 10000U, 30000, backendCheckAttempted));

  FakeStorage clearedStorage;
  SosQueue<FakeStorage> cleared(clearedStorage);
  assert(cleared.begin());
  clearedStorage.failSave = true;
  assert(cleared.clearPerson());
  assert(cleared.ready());
  clearedStorage.failSave = false;
  assert(cleared.setPerson(personA, assignmentA));
  assert(cleared.enqueue() == SosEnqueueResult::Saved);
  const SosEvent originalEvent = clearedStorage.data.events[0];
  assert(cleared.clearPerson());
  assert(std::memcmp(&originalEvent, &clearedStorage.data.events[0], sizeof(originalEvent)) == 0);
  assert(cleared.headState() == SosHeadState::Unconfirmed);
  assert(!sosRetryDue(cleared.headState(), 6000, 1000, 5000, false));
  const size_t beforeClearBlocked = sender.ids.size();
  const SosSendResult noConfirmedAssignment = cleared.send(true, sender);
  assert(noConfirmedAssignment == SosSendResult::AssignmentMismatch);
  assert(sender.ids.size() == beforeClearBlocked);
  backendCheckAttempted = true;
  smartstick::network::updateBackendCheckAfterSos(noConfirmedAssignment, backendCheckAttempted);
  assert(!smartstick::network::backendCheckDue(6000, 1000, 30000, backendCheckAttempted));
  assert(cleared.enqueue() == SosEnqueueResult::SavedUnbound);
  SosQueue<FakeStorage> afterClearRestart(clearedStorage);
  assert(afterClearRestart.begin());
  assert(afterClearRestart.count() == 2);
  assert(afterClearRestart.send(true, sender) == SosSendResult::AssignmentMismatch);
  assert(sender.ids.size() == beforeClearBlocked);
  assert(afterClearRestart.setPerson(personA, assignmentA));
  assert(afterClearRestart.headState() == SosHeadState::Pending);
  assert(afterClearRestart.send(true, sender) == SosSendResult::Sent);
  assert(sender.ids.back() == "sos-0000000000000001");
  assert(afterClearRestart.headState() == SosHeadState::Unbound);
  assert(afterClearRestart.send(true, sender) == SosSendResult::Unbound);
  assert(afterClearRestart.count() == 1);

  FakeStorage clearFailureStorage;
  SosQueue<FakeStorage> clearFailure(clearFailureStorage);
  assert(clearFailure.begin());
  assert(clearFailure.setPerson(personA, assignmentA));
  assert(clearFailure.enqueue() == SosEnqueueResult::Saved);
  const SosQueueData beforeFailedClear = clearFailureStorage.data;
  clearFailureStorage.failSave = true;
  assert(!clearFailure.clearPerson());
  assert(std::memcmp(&beforeFailedClear, &clearFailureStorage.data, sizeof(beforeFailedClear)) == 0);
  assert(!clearFailure.ready());
  assert(clearFailure.send(true, sender) == SosSendResult::StorageFailed);
  assert(clearFailure.enqueue() == SosEnqueueResult::Unavailable);

  FakeStorage diagnosticStorage;
  SosQueue<FakeStorage> diagnosticQueue(diagnosticStorage);
  SosQueueDiagnostics diagnostics;
  FakeLogger logger;
  diagnostics.report(diagnosticQueue, logger);
  assert(logger.errors.size() == 1);
  assert(logger.errors.back().find("broj događaja nije pouzdan") != std::string::npos);
  diagnostics.report(diagnosticQueue, logger);
  assert(logger.errors.size() == 1);
  assert(diagnosticQueue.begin());
  diagnostics.report(diagnosticQueue, logger);
  assert(logger.infos.size() == 1);
  assert(logger.infos.back().find("spremnost SOS-a nije potvrđena") != std::string::npos);
  assert(diagnosticQueue.setPerson(personA, assignmentA));
  assert(diagnosticQueue.enqueue() == SosEnqueueResult::Saved);
  diagnostics.report(diagnosticQueue, logger);
  assert(logger.warnings.back().find("1 događaj;") != std::string::npos);
  assert(logger.warnings.back().find("isporuka nije potvrđena") != std::string::npos);
  assert(logger.warnings.back().find(personA) == std::string::npos);
  assert(logger.warnings.back().find(assignmentA) == std::string::npos);
  const size_t warningsBeforeRepeat = logger.warnings.size();
  diagnostics.report(diagnosticQueue, logger);
  assert(logger.warnings.size() == warningsBeforeRepeat);
  assert(diagnosticQueue.clearPerson());
  diagnostics.report(diagnosticQueue, logger);
  assert(logger.warnings.back().find("trenutačna dodjela nije potvrđena") != std::string::npos);
  assert(diagnosticQueue.setPerson(personB, assignmentB));
  diagnostics.report(diagnosticQueue, logger);
  assert(logger.warnings.back().find("pripada drugoj dodjeli") != std::string::npos);
  const size_t attemptsBeforeReport = sender.ids.size();
  for (size_t index = 1; index < kMaxPendingSosEvents; ++index) {
    assert(diagnosticQueue.enqueue() == SosEnqueueResult::Saved);
  }
  const SosQueueData beforeReport = diagnosticStorage.data;
  diagnostics.report(diagnosticQueue, logger);
  assert(logger.warnings.back().find("16 događaja") != std::string::npos);
  assert(logger.errors.back().find("red je pun") != std::string::npos);
  const size_t errorsWhenFull = logger.errors.size();
  diagnostics.report(diagnosticQueue, logger);
  assert(logger.errors.size() == errorsWhenFull);
  assert(diagnosticQueue.count() == kMaxPendingSosEvents);
  assert(std::memcmp(&beforeReport, &diagnosticStorage.data, sizeof(beforeReport)) == 0);
  assert(sender.ids.size() == attemptsBeforeReport);
  assert(logger.warnings.back().find(personA) == std::string::npos);
  assert(logger.warnings.back().find(personB) == std::string::npos);
  assert(logger.warnings.back().find(assignmentB) == std::string::npos);
  diagnosticStorage.failSave = true;
  assert(!diagnosticQueue.clearPerson());
  diagnostics.report(diagnosticQueue, logger);
  assert(logger.errors.back().find("broj događaja nije pouzdan") != std::string::npos);
  assert(logger.errors.back().find("16") == std::string::npos);

  FakeStorage unknownStorage;
  SosQueue<FakeStorage> unknownQueue(unknownStorage);
  SosQueueDiagnostics unknownDiagnostics;
  assert(unknownQueue.begin());
  assert(unknownQueue.enqueue() == SosEnqueueResult::SavedUnbound);
  unknownDiagnostics.report(unknownQueue, logger);
  assert(logger.warnings.back().find("nema potvrđenu dodjelu") != std::string::npos);

  assert(!sosRetryDue(SosHeadState::Unavailable, 6000, 1000, 5000, false));
  assert(!sosRetryDue(SosHeadState::Empty, 6000, 1000, 5000, false));
  assert(!sosRetryDue(SosHeadState::Pending, 3998, UINT32_MAX - 1000U, 5000, true));
  assert(sosRetryDue(SosHeadState::Pending, 3999, UINT32_MAX - 1000U, 5000, true));

  FakeStorage retryStorage;
  FakeSender retrySender;
  retrySender.result = SosDelivery::NoRecipients;
  SosQueue<FakeStorage> retryQueue(retryStorage);
  assert(retryQueue.begin());
  assert(retryQueue.setPerson(personA, assignmentA));
  assert(retryQueue.enqueue() == SosEnqueueResult::Saved);
  assert(retryQueue.setPerson(personB, assignmentB));
  bool retryAttempted = false;
  uint32_t lastRetryAt = 0;
  auto retry = [&](uint32_t now) {
    if (sosRetryDue(retryQueue.headState(), now, lastRetryAt, 5000, retryAttempted)) {
      retryAttempted = true;
      lastRetryAt = now;
      assert(retryQueue.send(true, retrySender) == SosSendResult::NoRecipients);
    }
  };
  retry(1000);
  retry(6000);
  assert(!retryAttempted && retrySender.ids.empty() && retryQueue.count() == 1);
  assert(retryQueue.setPerson(personA, assignmentA));
  retry(6001);
  assert(retryQueue.setPerson(personB, assignmentB));
  retry(8000);
  assert(retryQueue.setPerson(personA, assignmentA));
  retry(11000);
  assert(retrySender.ids.size() == 1 && retryQueue.count() == 1);
  retry(11001);
  assert(retrySender.ids.size() == 2 && retrySender.ids[0] == retrySender.ids[1]);
  assert(retryQueue.count() == 1);

  std::cout << "Host test trajnog SOS reda je prošao.\n";
}
