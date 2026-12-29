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

  SosDelivery sendSos(const char* id) {
    ids.emplace_back(id);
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
  storage.data.version = 2;
  assert(!unavailable.begin());
  storage.data.version = 1;
  storage.data.count = kMaxPendingSosEvents + 1;
  assert(!unavailable.begin());
  storage.data = full;
  std::memcpy(storage.data.ids[1], storage.data.ids[0], kSosIdBytes);
  assert(!unavailable.begin());

  FakeStorage exhaustedStorage;
  exhaustedStorage.exists = true;
  exhaustedStorage.data.version = 1;
  std::memset(exhaustedStorage.data.lastId, 0xff, kSosIdBytes);
  SosQueue<FakeStorage> exhaustedQueue(exhaustedStorage);
  assert(exhaustedQueue.begin());
  assert(exhaustedQueue.enqueue() == SosEnqueueResult::IdExhausted);
  assert(exhaustedQueue.count() == 0);

  FakeStorage uncertainStorage;
  SosQueue<FakeStorage> uncertain(uncertainStorage);
  assert(uncertain.begin());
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

  std::cout << "Host test trajnog SOS reda je prošao.\n";
}
