#ifndef SMARTSTICK_MOTOR_OUTPUT_H
#define SMARTSTICK_MOTOR_OUTPUT_H

#include <stdint.h>

namespace smartstick {
namespace motors {

class MotorOutput {
 public:
  virtual ~MotorOutput() {}
  virtual bool begin() = 0;
  virtual bool write(uint8_t leftDuty, uint8_t rightDuty) = 0;
};

class SimulatedMotorOutput : public MotorOutput {
 public:
  SimulatedMotorOutput();

  bool begin() override;
  bool write(uint8_t leftDuty, uint8_t rightDuty) override;

 private:
  uint8_t leftDuty_;
  uint8_t rightDuty_;
};

class PwmMotorOutput : public MotorOutput {
 public:
  PwmMotorOutput(int leftPin, int rightPin);

  bool begin() override;
  bool write(uint8_t leftDuty, uint8_t rightDuty) override;

 private:
  int leftPin_;
  int rightPin_;
  bool configured_;
};

}
}

#endif
