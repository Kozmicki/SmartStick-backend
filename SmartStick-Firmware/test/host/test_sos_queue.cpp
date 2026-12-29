#include "telemetry/SosQueue.h"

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

}

int main() {
  FakeStorage storage;
  FakeSender sender;
  SosQueue<FakeStorage> queue(storage);
  assert(queue.begin());
  assert(queue.count() == 0);
  assert(queue.send(true, sender) == SosSendResult::NothingToSend);
  const char personA[] = "0123456789abcdef01234567";
  const char personB[] = "fedcba9876543210fedcba98";
  const char assignmentA[] = "aaaaaaaaaaaaaaaaaaaaaaaa";
  const char assignmentB[] = "bbbbbbbbbbbbbbbbbbbbbbbb";
  assert(queue.setPerson(personA, assignmentA));
  assert(queue.enqueue() == SosEnqueueResult::Saved);
  assert(queue.enqueue() == SosEnqueueResult::Saved);
  assert(queue.send(false, sender) == SosSendResult::NothingToSend);
  assert(sender.ids.empty());

  SosQueue<FakeStorage> afterRestart(storage);
  assert(afterRestart.begin());
  assert(afterRestart.count() == 2);
  sender.result = SosDelivery::NoRecipients;
  assert(afterRestart.send(true, sender) == SosSendResult::NoRecipients);
  assert(afterRestart.count() == 2);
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
  const size_t beforeBlocked = sender.ids.size();
  assert(reassigned.send(true, sender) == SosSendResult::AssignmentMismatch);
  assert(sender.ids.size() == beforeBlocked);
  SosQueue<FakeStorage> reassignedRestart(reassignedStorage);
  assert(reassignedRestart.begin());
  assert(reassignedRestart.send(true, sender) == SosSendResult::AssignmentMismatch);
  assert(reassignedRestart.setPerson(personA, assignmentB));
  assert(reassignedRestart.send(true, sender) == SosSendResult::AssignmentMismatch);
  assert(reassignedRestart.setPerson(personA, assignmentA));
  sender.result = SosDelivery::AssignmentMismatch;
  assert(reassignedRestart.send(true, sender) == SosSendResult::AssignmentMismatch);
  assert(reassignedRestart.count() == 1);
  sender.result = SosDelivery::Stored;
  assert(reassignedRestart.send(true, sender) == SosSendResult::Sent);
  assert(sender.people.back() == personA);

  FakeStorage unboundStorage;
  SosQueue<FakeStorage> unbound(unboundStorage);
  assert(unbound.begin());
  assert(unbound.enqueue() == SosEnqueueResult::SavedUnbound);
  assert(unbound.setPerson(personA, assignmentA));
  assert(unbound.send(true, sender) == SosSendResult::Unbound);
  assert(unbound.count() == 1);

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
  const size_t beforeClearBlocked = sender.ids.size();
  assert(cleared.send(true, sender) == SosSendResult::AssignmentMismatch);
  assert(sender.ids.size() == beforeClearBlocked);
  assert(cleared.enqueue() == SosEnqueueResult::SavedUnbound);
  SosQueue<FakeStorage> afterClearRestart(clearedStorage);
  assert(afterClearRestart.begin());
  assert(afterClearRestart.count() == 2);
  assert(afterClearRestart.send(true, sender) == SosSendResult::AssignmentMismatch);
  assert(sender.ids.size() == beforeClearBlocked);
  assert(afterClearRestart.setPerson(personA, assignmentA));
  assert(afterClearRestart.send(true, sender) == SosSendResult::Sent);
  assert(sender.ids.back() == "sos-0000000000000001");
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

  std::cout << "Host test trajnog SOS reda je prošao.\n";
}
