#include "PanNetif.h"

#include <cstdlib>
#include <cstring>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif_types.h"
#include "esp_pan_api.h"
#include "freertos/FreeRTOS.h"
#include "freertos/portmacro.h"

namespace {

constexpr size_t kEthernetHeaderLength = 14;
const char kLogTag[] = "SmartStickPAN";

struct PanDriver {
  esp_netif_driver_base_t base;
  uint16_t handle;
  esp_pan_mac_addr_t macAddress;
};

esp_netif_t* panNetif = nullptr;
PanDriver* panDriver = nullptr;
portMUX_TYPE panHandleMux = portMUX_INITIALIZER_UNLOCKED;

esp_err_t transmit(void* driverHandle, void* frameData, size_t frameLength) {
  PanDriver* driver = static_cast<PanDriver*>(driverHandle);
  if (driver == nullptr || frameData == nullptr ||
      frameLength < kEthernetHeaderLength ||
      frameLength - kEthernetHeaderLength > UINT16_MAX) {
    return ESP_ERR_INVALID_STATE;
  }

  portENTER_CRITICAL(&panHandleMux);
  const uint16_t handle = driver->handle;
  portEXIT_CRITICAL(&panHandleMux);
  if (handle == ESP_PAN_INVALID_HANDLE) {
    return ESP_ERR_INVALID_STATE;
  }

  const uint8_t* frame = static_cast<const uint8_t*>(frameData);
  const uint16_t protocol =
      static_cast<uint16_t>((frame[12] << 8) | frame[13]);
  const uint16_t payloadLength =
      static_cast<uint16_t>(frameLength - kEthernetHeaderLength);
  return esp_pan_write(
      handle, frame, frame + ESP_PAN_MAC_ADDR_LEN, protocol,
      payloadLength, frame + kEthernetHeaderLength, false);
}

void freeReceiveBuffer(void*, void* buffer) {
  std::free(buffer);
}

esp_err_t attach(esp_netif_t* netif, void* driverArgument) {
  PanDriver* driver = static_cast<PanDriver*>(driverArgument);
  driver->base.netif = netif;

  esp_netif_driver_ifconfig_t driverConfig = {};
  driverConfig.handle = driver;
  driverConfig.transmit = transmit;
  driverConfig.driver_free_rx_buffer = freeReceiveBuffer;

  esp_err_t result = esp_netif_set_driver_config(netif, &driverConfig);
  if (result != ESP_OK) {
    return result;
  }
  return esp_netif_set_mac(netif, driver->macAddress);
}

void gotIpHandler(void*, esp_event_base_t, int32_t, void* eventData) {
  const ip_event_got_ip_t* event =
      static_cast<const ip_event_got_ip_t*>(eventData);
  if (event == nullptr || event->esp_netif != panNetif) {
    return;
  }
  const esp_err_t result = esp_netif_set_default_netif(panNetif);
  if (result != ESP_OK) {
    ESP_LOGE(kLogTag, "PAN sučelje nije postavljeno kao zadani mrežni put.");
  }
}

}

namespace smartstick {
namespace network {
namespace pan {

esp_err_t initialize(const uint8_t* macAddress) {
  if (panNetif != nullptr || macAddress == nullptr) {
    return ESP_ERR_INVALID_STATE;
  }

  panDriver = static_cast<PanDriver*>(std::calloc(1, sizeof(PanDriver)));
  if (panDriver == nullptr) {
    return ESP_ERR_NO_MEM;
  }
  panDriver->base.post_attach = attach;
  portENTER_CRITICAL(&panHandleMux);
  panDriver->handle = ESP_PAN_INVALID_HANDLE;
  portEXIT_CRITICAL(&panHandleMux);
  std::memcpy(panDriver->macAddress, macAddress, ESP_PAN_MAC_ADDR_LEN);

  esp_netif_inherent_config_t baseConfig = ESP_NETIF_INHERENT_DEFAULT_ETH();
  baseConfig.if_key = "SMARTSTICK_PAN";
  baseConfig.if_desc = "SmartStick Bluetooth PAN";
  baseConfig.route_prio = 60;

  esp_netif_config_t config = {};
  config.base = &baseConfig;
  config.stack = ESP_NETIF_NETSTACK_DEFAULT_ETH;
  panNetif = esp_netif_new(&config);
  if (panNetif == nullptr) {
    std::free(panDriver);
    panDriver = nullptr;
    return ESP_ERR_NO_MEM;
  }
  esp_err_t result = esp_netif_attach(panNetif, panDriver);
  if (result == ESP_OK) {
    result = esp_event_handler_register(
        IP_EVENT, IP_EVENT_ETH_GOT_IP, gotIpHandler, nullptr);
  }
  return result;
}

esp_netif_t* interface() {
  return panNetif;
}

void setConnected(uint16_t handle) {
  if (panNetif == nullptr || panDriver == nullptr) {
    return;
  }

  portENTER_CRITICAL(&panHandleMux);
  panDriver->handle = handle;
  portEXIT_CRITICAL(&panHandleMux);
  esp_netif_action_start(panNetif, nullptr, 0, nullptr);
  esp_netif_action_connected(panNetif, nullptr, 0, nullptr);
}

void setDisconnected() {
  if (panNetif == nullptr || panDriver == nullptr) {
    return;
  }

  portENTER_CRITICAL(&panHandleMux);
  panDriver->handle = ESP_PAN_INVALID_HANDLE;
  portEXIT_CRITICAL(&panHandleMux);
  esp_netif_action_disconnected(panNetif, nullptr, 0, nullptr);
  esp_netif_action_stop(panNetif, nullptr, 0, nullptr);
}

esp_err_t receive(const uint8_t* destination, const uint8_t* source,
                  uint16_t protocol, const uint8_t* payload, uint16_t length) {
  if (panNetif == nullptr || destination == nullptr || source == nullptr ||
      payload == nullptr || length == 0) {
    return ESP_ERR_INVALID_ARG;
  }

  const size_t frameLength = kEthernetHeaderLength + length;
  uint8_t* frame = static_cast<uint8_t*>(std::malloc(frameLength));
  if (frame == nullptr) {
    return ESP_ERR_NO_MEM;
  }

  std::memcpy(frame, destination, ESP_PAN_MAC_ADDR_LEN);
  std::memcpy(frame + ESP_PAN_MAC_ADDR_LEN, source, ESP_PAN_MAC_ADDR_LEN);
  frame[12] = static_cast<uint8_t>(protocol >> 8);
  frame[13] = static_cast<uint8_t>(protocol & 0xFF);
  std::memcpy(frame + kEthernetHeaderLength, payload, length);
  return esp_netif_receive(panNetif, frame, frameLength, nullptr);
}

}
}
}
