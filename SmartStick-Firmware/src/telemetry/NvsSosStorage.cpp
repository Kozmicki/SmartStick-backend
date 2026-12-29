#include "telemetry/NvsSosStorage.h"

#include "nvs.h"

namespace smartstick {
namespace telemetry {

SosStorageLoad NvsSosStorage::load(SosQueueData& data) {
  nvs_handle_t handle;
  if (nvs_open("smartstick_sos", NVS_READWRITE, &handle) != ESP_OK) {
    return SosStorageLoad::Error;
  }
  size_t size = sizeof(data);
  const esp_err_t result = nvs_get_blob(handle, "queue", &data, &size);
  nvs_close(handle);
  if (result == ESP_ERR_NVS_NOT_FOUND) return SosStorageLoad::Missing;
  if (result != ESP_OK || size != sizeof(data)) return SosStorageLoad::Error;
  return SosStorageLoad::Loaded;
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
