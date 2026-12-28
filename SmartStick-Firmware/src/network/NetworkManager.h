#ifndef SMARTSTICK_NETWORK_MANAGER_H
#define SMARTSTICK_NETWORK_MANAGER_H

namespace smartstick {
namespace network {

class NetworkManager {
 public:
  NetworkManager();

  bool begin();
  void loop();
  bool isConnected() const;

 private:
  void startNextProfile(unsigned long now);

  bool started_;
  bool hasConfiguredProfile_;
  bool connecting_;
  bool wasConnected_;
  unsigned int nextProfileIndex_;
  unsigned long attemptStartedAt_;
  unsigned long retryAt_;
};

}
}

#endif
