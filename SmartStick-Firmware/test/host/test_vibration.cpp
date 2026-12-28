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
  FakeMotorOutput() : beginResult(true), writeResult(true), beginCount(0) {}

  bool begin() override {
    ++beginCount;
    return beginResult;
  }

  bool write(uint8_t leftDuty, uint8_t rightDuty) override {
    states.push_back({leftDuty, rightDuty});
    return writeResult;
  }

  bool beginResult;
  bool writeResult;
  unsigned int beginCount;
  std::vector<MotorState> states;
};

}

int main() {
  using smartstick::motors::VibrationManager;
  using smartstick::motors::VoiceFeedback;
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

  assert(!manager.startVoiceFeedback(VoiceFeedback::Listening, true, 1300));
  assert(manager.update(DeviationSide::OnRoute, false, 1300));
  assert(manager.startVoiceFeedback(VoiceFeedback::Listening, false, 1400));
  assert(manager.update(DeviationSide::OnRoute, false, 1400));
  assert(output.states.back().left == 180 && output.states.back().right == 180);
  assert(manager.update(DeviationSide::OnRoute, false, 1520));
  assert(!manager.voiceFeedbackActive());
  assert(output.states.back().left == 0 && output.states.back().right == 0);

  assert(manager.startVoiceFeedback(VoiceFeedback::Success, false, 1600));
  assert(manager.update(DeviationSide::OnRoute, false, 1600));
  assert(manager.update(DeviationSide::OnRoute, false, 1720));
  assert(output.states.back().left == 0 && output.states.back().right == 0);
  assert(manager.update(DeviationSide::OnRoute, false, 1840));
  assert(output.states.back().left == 180 && output.states.back().right == 180);
  assert(manager.update(DeviationSide::Right, true, 1850));
  assert(!manager.voiceFeedbackActive());
  assert(output.states.back().left == 0 && output.states.back().right == 180);
  assert(manager.update(DeviationSide::OnRoute, false, 1900));
  assert(output.states.back().left == 0 && output.states.back().right == 0);

  assert(manager.startVoiceFeedback(VoiceFeedback::Failure, false, UINT32_MAX - 100));
  assert(manager.update(DeviationSide::OnRoute, false, UINT32_MAX - 100));
  assert(manager.update(DeviationSide::OnRoute, false, 19));
  assert(output.states.back().left == 0 && output.states.back().right == 0);
  assert(manager.update(DeviationSide::OnRoute, false, 139));
  assert(output.states.back().left == 180 && output.states.back().right == 180);
  assert(manager.update(DeviationSide::OnRoute, false, 259));
  assert(output.states.back().left == 0 && output.states.back().right == 0);
  assert(manager.update(DeviationSide::OnRoute, false, 379));
  assert(output.states.back().left == 180 && output.states.back().right == 180);
  assert(manager.update(DeviationSide::OnRoute, false, 499));
  assert(!manager.voiceFeedbackActive());
  assert(output.states.back().left == 0 && output.states.back().right == 0);

  assert(manager.startVoiceFeedback(VoiceFeedback::Listening, false, 600));
  assert(!manager.startVoiceFeedback(VoiceFeedback::Success, false, 600));
  assert(manager.update(DeviationSide::Unknown, true, 600));
  assert(!manager.voiceFeedbackActive());
  assert(output.states.back().left == 0 && output.states.back().right == 0);

  FakeMotorOutput interruptedOutput;
  VibrationManager interruptedManager(interruptedOutput);
  assert(interruptedManager.begin());
  interruptedOutput.writeResult = false;
  assert(!interruptedManager.update(DeviationSide::Left, true, 0));
  interruptedOutput.writeResult = true;
  assert(interruptedManager.update(DeviationSide::OnRoute, false, 10));
  assert(interruptedOutput.states.size() == 2);
  assert(interruptedOutput.states.back().left == 0 &&
         interruptedOutput.states.back().right == 0);

  FakeMotorOutput failedOutput;
  failedOutput.beginResult = false;
  VibrationManager failedManager(failedOutput);
  assert(!failedManager.begin());
  assert(!failedManager.update(DeviationSide::Left, true, 0));

  std::cout << "Svi testovi simulacije vibro motora su prošli.\n";
  return 0;
}
