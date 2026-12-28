#ifndef SMARTSTICK_PLATFORM_PREFERENCES_H
#define SMARTSTICK_PLATFORM_PREFERENCES_H

#include <stddef.h>

#include "nvs.h"

class Preferences {
 public:
  Preferences();

  bool begin(const char* name, bool readOnly = false);
  void end();
  bool isKey(const char* key) const;
  bool remove(const char* key);
  size_t getString(const char* key, char* value, size_t maxLength) const;
  size_t putString(const char* key, const char* value);

 private:
  nvs_handle_t handle_;
  bool started_;
  bool readOnly_;
};

#endif
