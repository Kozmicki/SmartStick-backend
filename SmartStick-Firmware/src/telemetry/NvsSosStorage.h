#ifndef SMARTSTICK_NVS_SOS_STORAGE_H
#define SMARTSTICK_NVS_SOS_STORAGE_H

#include "telemetry/SosQueue.h"

namespace smartstick {
namespace telemetry {

class NvsSosStorage {
 public:
  SosStorageLoad load(SosQueueData& data);
  bool save(const SosQueueData& data);
};

}
}

#endif
