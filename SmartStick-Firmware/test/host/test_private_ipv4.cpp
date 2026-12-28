#include "network/PrivateIpv4.h"

#include <cassert>
#include <iostream>

int main() {
  using smartstick::network::isPrivateIpv4Address;

  assert(isPrivateIpv4Address("10.0.0.1"));
  assert(isPrivateIpv4Address("172.16.0.1"));
  assert(isPrivateIpv4Address("172.31.255.254"));
  assert(isPrivateIpv4Address("192.168.1.10"));

  assert(!isPrivateIpv4Address(nullptr));
  assert(!isPrivateIpv4Address(""));
  assert(!isPrivateIpv4Address("localhost"));
  assert(!isPrivateIpv4Address("127.0.0.1"));
  assert(!isPrivateIpv4Address("169.254.1.1"));
  assert(!isPrivateIpv4Address("8.8.8.8"));
  assert(!isPrivateIpv4Address("172.15.0.1"));
  assert(!isPrivateIpv4Address("172.32.0.1"));
  assert(!isPrivateIpv4Address("192.167.1.1"));
  assert(!isPrivateIpv4Address("192.168.1.256"));
  assert(!isPrivateIpv4Address("192.168.01.10"));
  assert(!isPrivateIpv4Address("192.168.1.10/path"));
  assert(!isPrivateIpv4Address("192.168.1.10."));

  std::cout << "Svi testovi privatne IPv4 adrese su prošli.\n";
  return 0;
}
