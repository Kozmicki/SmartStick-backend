#ifndef SMARTSTICK_GPS_MANAGER_H
#define SMARTSTICK_GPS_MANAGER_H

#include "gps/GPSSimulator.h"

namespace smartstick {
namespace gps {

class GPSManager {
 public:
  explicit GPSManager(GPSSimulator& simulator);

  bool begin();
  bool poll(GpsFix& fix);
  bool isFinished() const;

 private:
  GPSSimulator& simulator_;
  bool started_;
};

}
}

#endif
