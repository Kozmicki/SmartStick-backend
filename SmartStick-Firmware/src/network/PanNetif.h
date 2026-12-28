#ifndef SMARTSTICK_PAN_NETIF_H
#define SMARTSTICK_PAN_NETIF_H

#include <stdint.h>

#include "esp_err.h"
#include "esp_netif.h"

namespace smartstick {
namespace network {
namespace pan {

esp_err_t initialize(const uint8_t* macAddress);
esp_netif_t* interface();
void setConnected(uint16_t handle);
void setDisconnected();
esp_err_t receive(const uint8_t* destination, const uint8_t* source,
                  uint16_t protocol, const uint8_t* payload, uint16_t length);

}
}
}

#endif
