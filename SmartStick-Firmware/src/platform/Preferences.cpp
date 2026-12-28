#include "Preferences.h"

#include <cstring>

Preferences::Preferences() : handle_(0), started_(false), readOnly_(false) {}

bool Preferences::begin(const char* name, bool readOnly) {
  if (started_ || name == nullptr) {
    return false;
  }

  const esp_err_t result = nvs_open(
      name, readOnly ? NVS_READONLY : NVS_READWRITE, &handle_);
  if (result != ESP_OK) {
    return false;
  }
  started_ = true;
  readOnly_ = readOnly;
  return true;
}

void Preferences::end() {
  if (started_) {
    nvs_close(handle_);
    started_ = false;
  }
}

bool Preferences::isKey(const char* key) const {
  size_t length = 0;
  return started_ && key != nullptr &&
      nvs_get_str(handle_, key, nullptr, &length) == ESP_OK;
}

bool Preferences::remove(const char* key) {
  return started_ && !readOnly_ && key != nullptr &&
      nvs_erase_key(handle_, key) == ESP_OK;
}

size_t Preferences::getString(const char* key, char* value, size_t maxLength) const {
  if (!started_ || key == nullptr || value == nullptr || maxLength == 0) {
    return 0;
  }

  size_t length = maxLength;
  if (nvs_get_str(handle_, key, value, &length) != ESP_OK) {
    return 0;
  }
  return length;
}

size_t Preferences::putString(const char* key, const char* value) {
  if (!started_ || readOnly_ || key == nullptr || value == nullptr ||
      nvs_set_str(handle_, key, value) != ESP_OK ||
      nvs_commit(handle_) != ESP_OK) {
    return 0;
  }
  return std::strlen(value);
}
