#include "telemetry/NvsSosStorage.h"

#include "nvs.h"

namespace smartstick {
namespace telemetry {

namespace {
struct LegacySosQueueData {
  uint8_t version;
  uint8_t count;
  uint8_t lastId[kSosIdBytes];
  uint8_t ids[kMaxPendingSosEvents][kSosIdBytes];
};
}

SosStorageLoad NvsSosStorage::load(SosQueueData& data) {
  nvs_handle_t handle;
  if (nvs_open("smartstick_sos", NVS_READWRITE, &handle) != ESP_OK) {
    return SosStorageLoad::Error;
  }
  uint8_t bytes[sizeof(SosQueueData)] = {};
  size_t size = sizeof(bytes);
  const esp_err_t result = nvs_get_blob(handle, "queue", bytes, &size);
  nvs_close(handle);
  if (result == ESP_ERR_NVS_NOT_FOUND) return SosStorageLoad::Missing;
  if (result != ESP_OK) return SosStorageLoad::Error;
  if (size == sizeof(data) && bytes[0] == 2) {
    std::memcpy(&data, bytes, sizeof(data));
    return SosStorageLoad::Loaded;
  }
  if (size != sizeof(LegacySosQueueData) || bytes[0] != 1) return SosStorageLoad::Error;
  LegacySosQueueData legacy = {};
  std::memcpy(&legacy, bytes, sizeof(legacy));
  if (legacy.count > kMaxPendingSosEvents) return SosStorageLoad::Error;
  data = {};
  data.version = 2;
  data.count = legacy.count;
  std::memcpy(data.lastId, legacy.lastId, kSosIdBytes);
  for (size_t index = 0; index < legacy.count; ++index) {
    std::memcpy(data.events[index].id, legacy.ids[index], kSosIdBytes);
  }
  return SosStorageLoad::Legacy;
}

bool NvsSosStorage::save(const SosQueueData& data) {
  nvs_handle_t handle;
  if (nvs_open("smartstick_sos", NVS_READWRITE, &handle) != ESP_OK) return false;
  const esp_err_t result = nvs_set_blob(handle, "queue", &data, sizeof(data));
  const esp_err_t committed = result == ESP_OK ? nvs_commit(handle) : result;
  nvs_close(handle);
  return committed == ESP_OK;
}

}
}
