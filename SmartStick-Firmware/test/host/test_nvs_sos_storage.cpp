#include "telemetry/NvsSosStorage.h"
#include "nvs.h"

#include <cassert>
#include <cstring>
#include <iostream>
#include <vector>

namespace {

bool failOpen = false;
bool failSet = false;
bool failCommit = false;
std::vector<uint8_t> saved;
std::vector<uint8_t> pending;

}

esp_err_t nvs_open(const char* name, int mode, nvs_handle_t* handle) {
  assert(std::strcmp(name, "smartstick_sos") == 0);
  assert(mode == NVS_READWRITE);
  if (failOpen) return 3;
  *handle = 1;
  return ESP_OK;
}

void nvs_close(nvs_handle_t) {}

esp_err_t nvs_get_blob(nvs_handle_t, const char* key, void* value, size_t* length) {
  assert(std::strcmp(key, "queue") == 0);
  if (saved.empty()) return ESP_ERR_NVS_NOT_FOUND;
  if (*length < saved.size()) return ESP_ERR_NVS_INVALID_LENGTH;
  std::memcpy(value, saved.data(), saved.size());
  *length = saved.size();
  return ESP_OK;
}

esp_err_t nvs_set_blob(nvs_handle_t, const char* key, const void* value, size_t length) {
  assert(std::strcmp(key, "queue") == 0);
  if (failSet) return 3;
  const uint8_t* bytes = static_cast<const uint8_t*>(value);
  pending.assign(bytes, bytes + length);
  return ESP_OK;
}

esp_err_t nvs_commit(nvs_handle_t) {
  if (failCommit) return 3;
  saved = pending;
  return ESP_OK;
}

int main() {
  using namespace smartstick::telemetry;
  NvsSosStorage storage;
  SosQueueData data = {};
  data.version = 1;
  data.lastId[kSosIdBytes - 1] = 1;
  data.count = 1;
  std::memcpy(data.ids[0], data.lastId, kSosIdBytes);
  SosQueueData loaded = {};
  assert(storage.load(loaded) == SosStorageLoad::Missing);
  assert(storage.save(data));
  assert(storage.load(loaded) == SosStorageLoad::Loaded);
  assert(std::memcmp(&data, &loaded, sizeof(data)) == 0);

  failOpen = true;
  assert(storage.load(loaded) == SosStorageLoad::Error);
  assert(!storage.save(data));
  failOpen = false;
  failSet = true;
  assert(!storage.save(data));
  failSet = false;
  failCommit = true;
  assert(!storage.save(data));
  failCommit = false;

  saved.pop_back();
  assert(storage.load(loaded) == SosStorageLoad::Error);
  saved.resize(sizeof(data) + 1);
  assert(storage.load(loaded) == SosStorageLoad::Error);

  std::cout << "Host test SOS NVS adaptera je prošao.\n";
}
