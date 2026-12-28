#include "motors/VibrationManager.h"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <vector>

namespace {

struct MotorState {
  uint8_t left;
  uint8_t right;
};

class FakeMotorOutput : public smartstick::motors::MotorOutput {
 public:
  FakeMotorOutput() : beginResult(true), beginCount(0) {}

  bool begin() override {
    ++beginCount;
    return beginResult;
  }

  bool write(uint8_t leftDuty, uint8_t rightDuty) override {
    states.push_back({leftDuty, rightDuty});
    return true;
  }

  bool beginResult;
  unsigned int beginCount;
  std::vector<MotorState> states;
};

}

int main() {
  using smartstick::motors::VibrationManager;
  using smartstick::navigation::DeviationSide;

  FakeMotorOutput output;
  VibrationManager manager(output);
  assert(manager.begin());
  assert(output.beginCount == 1);
  assert(output.states.empty());

  assert(manager.update(DeviationSide::Left, true, 100));
  assert(output.states.size() == 1);
  assert(output.states.back().left == 180 && output.states.back().right == 0);
  assert(manager.update(DeviationSide::Left, true, 200));
  assert(output.states.size() == 1);
  assert(manager.update(DeviationSide::Left, true, 350));
  assert(output.states.back().left == 0 && output.states.back().right == 0);

  assert(manager.update(DeviationSide::Right, true, 700));
  assert(output.states.back().left == 0 && output.states.back().right == 180);
  assert(manager.update(DeviationSide::Right, true, 950));
  assert(output.states.back().left == 0 && output.states.back().right == 0);

  assert(manager.update(DeviationSide::Left, false, 1000));
  assert(manager.update(DeviationSide::Unknown, true, 1100));
  assert(output.states.back().left == 0 && output.states.back().right == 0);
  assert(manager.update(DeviationSide::Left, true, 1200));
  assert(output.states.back().left == 180 && output.states.back().right == 0);

  FakeMotorOutput failedOutput;
  failedOutput.beginResult = false;
  VibrationManager failedManager(failedOutput);
  assert(!failedManager.begin());
  assert(!failedManager.update(DeviationSide::Left, true, 0));

  std::cout << "Svi testovi simulacije vibro motora su prošli.\n";
  return 0;
}
