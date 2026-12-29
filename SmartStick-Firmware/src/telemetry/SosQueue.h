#ifndef SMARTSTICK_SOS_QUEUE_H
#define SMARTSTICK_SOS_QUEUE_H

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace smartstick {
namespace telemetry {

constexpr size_t kMaxPendingSosEvents = 16;
constexpr size_t kSosIdBytes = 8;

struct SosQueueData {
  uint8_t version;
  uint8_t count;
  uint8_t lastId[kSosIdBytes];
  uint8_t ids[kMaxPendingSosEvents][kSosIdBytes];
};
static_assert(sizeof(SosQueueData) == 2 + kSosIdBytes * (1 + kMaxPendingSosEvents),
              "Neispravan format trajnog SOS reda.");

enum class SosStorageLoad { Loaded, Missing, Error };
enum class SosEnqueueResult { Saved, Full, Unavailable, IdExhausted };
enum class SosDelivery { Stored, NoRecipients, Failed };
enum class SosSendResult { NothingToSend, Sent, NoRecipients, SendFailed, StorageFailed };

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
      loaded.version = 1;
    } else if (loaded.version != 1 || loaded.count > kMaxPendingSosEvents) {
      return false;
    }
    const uint8_t zeroId[kSosIdBytes] = {};
    for (size_t index = 0; index < loaded.count; ++index) {
      if (std::memcmp(loaded.ids[index], zeroId, kSosIdBytes) == 0 ||
          std::memcmp(loaded.ids[index], loaded.lastId, kSosIdBytes) > 0 ||
          (index > 0 && std::memcmp(loaded.ids[index - 1], loaded.ids[index], kSosIdBytes) >= 0)) {
        return false;
      }
    }
    data_ = loaded;
    ready_ = true;
    return true;
  }

  bool ready() const { return ready_; }
  size_t count() const { return data_.count; }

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
    std::memcpy(next.ids[next.count], next.lastId, kSosIdBytes);
    ++next.count;
    if (!storage_.save(next)) {
      ready_ = false;
      return SosEnqueueResult::Unavailable;
    }
    data_ = next;
    return SosEnqueueResult::Saved;
  }

  template <typename Sender>
  SosSendResult send(bool online, Sender& sender) {
    if (!ready_) return SosSendResult::StorageFailed;
    if (!online || data_.count == 0) return SosSendResult::NothingToSend;

    const char hex[] = "0123456789abcdef";
    char eventId[4 + 2 * kSosIdBytes + 1] = "sos-";
    for (size_t index = 0; index < kSosIdBytes; ++index) {
      eventId[4 + index * 2] = hex[data_.ids[0][index] >> 4];
      eventId[5 + index * 2] = hex[data_.ids[0][index] & 0x0f];
    }
    const SosDelivery delivery = sender.sendSos(eventId);
    if (delivery == SosDelivery::NoRecipients) return SosSendResult::NoRecipients;
    if (delivery != SosDelivery::Stored) return SosSendResult::SendFailed;

    SosQueueData next = data_;
    for (size_t index = 1; index < next.count; ++index) {
      std::memcpy(next.ids[index - 1], next.ids[index], kSosIdBytes);
    }
    --next.count;
    std::memset(next.ids[next.count], 0, kSosIdBytes);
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
