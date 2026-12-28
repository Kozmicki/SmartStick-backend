#ifndef SMARTSTICK_TEST_PREFERENCES_H
#define SMARTSTICK_TEST_PREFERENCES_H

#include <cstring>
#include <map>
#include <string>

class Preferences {
 public:
  Preferences() : started_(false), readOnly_(false) {}

  bool begin(const char* name, bool readOnly = false) {
    if (name == nullptr) {
      return false;
    }
    namespace_ = name;
    readOnly_ = readOnly;
    started_ = true;
    return true;
  }

  void end() {
    started_ = false;
  }

  bool isKey(const char* key) const {
    return started_ && key != nullptr && values().find(storageKey(key)) != values().end();
  }

  bool remove(const char* key) {
    if (!started_ || readOnly_ || key == nullptr) {
      return false;
    }
    return values().erase(storageKey(key)) == 1;
  }

  size_t getString(const char* key, char* value, size_t maxLength) const {
    if (!started_ || key == nullptr || value == nullptr || maxLength == 0) {
      return 0;
    }
    const std::map<std::string, std::string>::const_iterator item = values().find(storageKey(key));
    if (item == values().end() || item->second.size() + 1 > maxLength) {
      return 0;
    }
    std::memcpy(value, item->second.c_str(), item->second.size() + 1);
    return item->second.size() + 1;
  }

  size_t putString(const char* key, const char* value) {
    if (!started_ || readOnly_ || key == nullptr || value == nullptr || writeFailure()) {
      return 0;
    }
    values()[storageKey(key)] = value;
    return std::strlen(value);
  }

  static void resetForTests() {
    values().clear();
    writeFailure() = false;
  }

  static void setValueForTests(const char* name, const char* key, const char* value) {
    values()[std::string(name) + ":" + key] = value;
  }

  static void setWriteFailureForTests(bool fail) {
    writeFailure() = fail;
  }

 private:
  std::string storageKey(const char* key) const {
    return namespace_ + ":" + key;
  }

  static std::map<std::string, std::string>& values() {
    static std::map<std::string, std::string> storage;
    return storage;
  }

  static bool& writeFailure() {
    static bool fail = false;
    return fail;
  }

  bool started_;
  bool readOnly_;
  std::string namespace_;
};

#endif
