#ifndef SMARTSTICK_GPS_FIX_H
#define SMARTSTICK_GPS_FIX_H

namespace smartstick {
namespace gps {

enum class GpsFixSource {
  Device,
  Simulation
};

struct GpsFix {
  double latitude;
  double longitude;
  double accuracyMeters;
  double speedMetersPerSecond;
  double headingDegrees;
  GpsFixSource source;
  char simulationRouteId[25];
  bool simulationRouteComplete;
};

}
}

#endif
