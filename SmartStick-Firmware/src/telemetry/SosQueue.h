#ifndef SMARTSTICK_SOS_QUEUE_H
#define SMARTSTICK_SOS_QUEUE_H

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace smartstick {
namespace telemetry {

constexpr size_t kMaxPendingSosEvents = 16;
constexpr size_t kSosIdBytes = 8;
constexpr size_t kSosPersonIdLength = 24;

struct SosEvent {
  uint8_t id[kSosIdBytes];
  char personId[kSosPersonIdLength + 1];
  char assignmentId[kSosPersonIdLength + 1];
};

struct SosQueueData {
  uint8_t version;
  uint8_t count;
  uint8_t lastId[kSosIdBytes];
  char lastPersonId[kSosPersonIdLength + 1];
  char lastAssignmentId[kSosPersonIdLength + 1];
  SosEvent events[kMaxPendingSosEvents];
};
static_assert(sizeof(SosQueueData) == 2 + kSosIdBytes + 2 * (kSosPersonIdLength + 1) +
              kMaxPendingSosEvents * (kSosIdBytes + 2 * (kSosPersonIdLength + 1)),
              "Neispravan format trajnog SOS reda.");

inline bool validSosPersonId(const char* value) {
  if (value == nullptr) return false;
  for (size_t index = 0; index < kSosPersonIdLength; ++index) {
    const char digit = value[index];
    if (!((digit >= '0' && digit <= '9') || (digit >= 'a' && digit <= 'f'))) return false;
  }
  return value[kSosPersonIdLength] == '\0';
}

enum class SosStorageLoad { Loaded, Legacy, Missing, Error };
enum class SosEnqueueResult { Saved, SavedUnbound, Full, Unavailable, IdExhausted };
enum class SosDelivery { Stored, NoRecipients, AssignmentMismatch, Failed };
enum class SosSendResult { NothingToSend, Sent, NoRecipients, Unbound, AssignmentMismatch, ServerAssignmentMismatch, SendFailed, StorageFailed };
enum class SosHeadState { Unavailable, Empty, Unbound, Unconfirmed, AssignmentMismatch, Pending };

template <typename Storage>
class SosQueue {
 public:
  explicit SosQueue(Storage& storage)
      : storage_(storage), data_(), ready_(false) {}

  bool begin() {
    ready_ = false;
    SosQueueData loaded = {};
    const SosStorageLoad result = storage_.load(loaded);
    if (result == SosStorageLoad::Error) return false;
    if (result == SosStorageLoad::Missing) {
      loaded.version = 2;
    } else if (loaded.version != 2 || loaded.count > kMaxPendingSosEvents) {
      return false;
    }
    if ((loaded.lastPersonId[0] == '\0') != (loaded.lastAssignmentId[0] == '\0') ||
        (loaded.lastPersonId[0] != '\0' &&
         (!validSosPersonId(loaded.lastPersonId) || !validSosPersonId(loaded.lastAssignmentId)))) return false;
    const uint8_t zeroId[kSosIdBytes] = {};
    for (size_t index = 0; index < loaded.count; ++index) {
      const SosEvent& event = loaded.events[index];
      if (std::memcmp(event.id, zeroId, kSosIdBytes) == 0 ||
          std::memcmp(event.id, loaded.lastId, kSosIdBytes) > 0 ||
          (index > 0 && std::memcmp(loaded.events[index - 1].id, event.id, kSosIdBytes) >= 0) ||
          ((event.personId[0] == '\0') != (event.assignmentId[0] == '\0')) ||
          (event.personId[0] != '\0' &&
           (!validSosPersonId(event.personId) || !validSosPersonId(event.assignmentId)))) {
        return false;
      }
    }
    if (result == SosStorageLoad::Legacy && !storage_.save(loaded)) return false;
    data_ = loaded;
    ready_ = true;
    return true;
  }

  bool ready() const { return ready_; }
  size_t count() const { return data_.count; }

  SosHeadState headState() const {
    if (!ready_) return SosHeadState::Unavailable;
    if (data_.count == 0) return SosHeadState::Empty;
    const SosEvent& event = data_.events[0];
    if (event.personId[0] == '\0') return SosHeadState::Unbound;
    if (data_.lastPersonId[0] == '\0') return SosHeadState::Unconfirmed;
    if (std::strcmp(event.personId, data_.lastPersonId) != 0 ||
        std::strcmp(event.assignmentId, data_.lastAssignmentId) != 0) {
      return SosHeadState::AssignmentMismatch;
    }
    return SosHeadState::Pending;
  }

  bool setPerson(const char* personId, const char* assignmentId) {
    if (!ready_ || !validSosPersonId(personId) || !validSosPersonId(assignmentId)) return false;
    if (std::strcmp(data_.lastPersonId, personId) == 0 &&
        std::strcmp(data_.lastAssignmentId, assignmentId) == 0) return true;
    SosQueueData next = data_;
    std::memcpy(next.lastPersonId, personId, sizeof(next.lastPersonId));
    std::memcpy(next.lastAssignmentId, assignmentId, sizeof(next.lastAssignmentId));
    if (!storage_.save(next)) {
      ready_ = false;
      return false;
    }
    data_ = next;
    return true;
  }

  bool clearPerson() {
    if (!ready_) return false;
    if (data_.lastPersonId[0] == '\0') return true;
    SosQueueData next = data_;
    std::memset(next.lastPersonId, 0, sizeof(next.lastPersonId));
    std::memset(next.lastAssignmentId, 0, sizeof(next.lastAssignmentId));
    if (!storage_.save(next)) {
      ready_ = false;
      return false;
    }
    data_ = next;
    return true;
  }

  SosEnqueueResult enqueue() {
    if (!ready_) return SosEnqueueResult::Unavailable;
    if (data_.count == kMaxPendingSosEvents) return SosEnqueueResult::Full;

    SosQueueData next = data_;
    bool incremented = false;
    for (size_t index = kSosIdBytes; index > 0; --index) {
      if (++next.lastId[index - 1] != 0) {
        incremented = true;
        break;
      }
    }
    if (!incremented) return SosEnqueueResult::IdExhausted;
    std::memcpy(next.events[next.count].id, next.lastId, kSosIdBytes);
    std::memcpy(next.events[next.count].personId, next.lastPersonId, sizeof(next.lastPersonId));
    std::memcpy(next.events[next.count].assignmentId, next.lastAssignmentId, sizeof(next.lastAssignmentId));
    ++next.count;
    if (!storage_.save(next)) {
      ready_ = false;
      return SosEnqueueResult::Unavailable;
    }
    data_ = next;
    return next.lastPersonId[0] == '\0' ? SosEnqueueResult::SavedUnbound : SosEnqueueResult::Saved;
  }

  template <typename Sender>
  SosSendResult send(bool online, Sender& sender) {
    if (!ready_) return SosSendResult::StorageFailed;
    if (!online || data_.count == 0) return SosSendResult::NothingToSend;
    const SosHeadState state = headState();
    if (state == SosHeadState::Unbound) return SosSendResult::Unbound;
    if (state == SosHeadState::Unconfirmed || state == SosHeadState::AssignmentMismatch) {
      return SosSendResult::AssignmentMismatch;
    }
    const SosEvent& event = data_.events[0];

    const char hex[] = "0123456789abcdef";
    char eventId[4 + 2 * kSosIdBytes + 1] = "sos-";
    for (size_t index = 0; index < kSosIdBytes; ++index) {
      eventId[4 + index * 2] = hex[event.id[index] >> 4];
      eventId[5 + index * 2] = hex[event.id[index] & 0x0f];
    }
    const SosDelivery delivery = sender.sendSos(eventId, event.personId, event.assignmentId);
    if (delivery == SosDelivery::NoRecipients) return SosSendResult::NoRecipients;
    if (delivery == SosDelivery::AssignmentMismatch) return SosSendResult::ServerAssignmentMismatch;
    if (delivery != SosDelivery::Stored) return SosSendResult::SendFailed;

    SosQueueData next = data_;
    for (size_t index = 1; index < next.count; ++index) {
      next.events[index - 1] = next.events[index];
    }
    --next.count;
    next.events[next.count] = {};
    if (!storage_.save(next)) {
      ready_ = false;
      return SosSendResult::StorageFailed;
    }
    data_ = next;
    return SosSendResult::Sent;
  }

 private:
  Storage& storage_;
  SosQueueData data_;
  bool ready_;
};

}
}

#endif
