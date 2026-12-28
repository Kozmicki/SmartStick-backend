#include "motors/VoiceFeedbackCoordinator.h"
#include "navigation/NavigationSignal.h"

#include <cassert>
#include <cstdint>
#include <iostream>

class FakeMotorOutput : public smartstick::motors::MotorOutput {
 public:
  bool begin() override { return true; }
  bool write(uint8_t leftDuty, uint8_t rightDuty) override {
    left = leftDuty;
    right = rightDuty;
    return !fail;
  }
  uint8_t left = 0;
  uint8_t right = 0;
  bool fail = false;
};

int main() {
  using namespace smartstick::motors;
  using smartstick::navigation::DeviationSide;
  using smartstick::navigation::NavigationSignal;
  FakeMotorOutput output;
  VibrationManager manager(output);
  assert(manager.begin());
  VoiceFeedbackCoordinator feedback(manager);

  assert(feedback.requestListening());
  assert(!feedback.requestOutcome(true));
  assert(feedback.listeningStatus() == ListeningFeedback::Pending);
  assert(feedback.update(DeviationSide::OnRoute, false, 100) == FeedbackUpdate::Ok);
  assert(feedback.listeningStatus() == ListeningFeedback::Active);
  assert(output.left == 180 && output.right == 180);
  assert(feedback.update(DeviationSide::OnRoute, false, 220) == FeedbackUpdate::Ok);
  assert(feedback.listeningStatus() == ListeningFeedback::Done);
  assert(output.left == 0 && output.right == 0);

  assert(feedback.requestOutcome(true));
  assert(feedback.update(DeviationSide::OnRoute, false, 300) == FeedbackUpdate::Ok);
  assert(output.left == 180 && output.right == 180);
  assert(feedback.update(DeviationSide::Left, true, 310) == FeedbackUpdate::Skipped);
  assert(output.left == 180 && output.right == 0);
  assert(feedback.update(DeviationSide::OnRoute, false, 320) == FeedbackUpdate::Ok);
  assert(output.left == 0 && output.right == 0);

  assert(feedback.requestListening());
  assert(feedback.update(DeviationSide::Right, true, 400) == FeedbackUpdate::Skipped);
  assert(feedback.listeningStatus() == ListeningFeedback::Skipped);
  assert(output.left == 0 && output.right == 180);
  assert(feedback.requestOutcome(false));
  assert(feedback.update(DeviationSide::Right, true, 405) == FeedbackUpdate::Skipped);
  assert(feedback.update(DeviationSide::OnRoute, false, 410) == FeedbackUpdate::Ok);
  assert(output.left == 0 && output.right == 0);
  assert(feedback.requestListening());
  assert(feedback.update(DeviationSide::OnRoute, false, 420) == FeedbackUpdate::Ok);
  assert(feedback.update(DeviationSide::Unknown, true, 430) == FeedbackUpdate::Skipped);
  assert(feedback.listeningStatus() == ListeningFeedback::Skipped);
  assert(output.left == 0 && output.right == 0);

  assert(feedback.requestListening());
  feedback.cancelListening();
  assert(feedback.update(DeviationSide::OnRoute, false, 500) == FeedbackUpdate::Ok);
  assert(feedback.listeningStatus() == ListeningFeedback::Cancelled);
  assert(output.left == 0 && output.right == 0);
  assert(feedback.requestListening());
  assert(feedback.update(DeviationSide::OnRoute, false, 600) == FeedbackUpdate::Ok);
  feedback.cancelListening();
  assert(feedback.update(DeviationSide::OnRoute, false, 610) == FeedbackUpdate::Ok);
  assert(output.left == 0 && output.right == 0);

  assert(feedback.requestListening());
  output.fail = true;
  assert(feedback.update(DeviationSide::OnRoute, false, 700) ==
         FeedbackUpdate::OutputFailed);
  assert(feedback.listeningStatus() == ListeningFeedback::Failed);

  FakeMotorOutput timedOutput;
  VibrationManager timedManager(timedOutput);
  assert(timedManager.begin());
  VoiceFeedbackCoordinator timedFeedback(timedManager);
  NavigationSignal signal(3000);
  bool expired = false;
  assert(signal.read(1000, expired) == DeviationSide::OnRoute && !expired);
  signal.publish(DeviationSide::Left, 1000);
  DeviationSide side = signal.read(1000, expired);
  assert(side == DeviationSide::Left && !expired);
  assert(timedFeedback.update(side, true, 1000) == FeedbackUpdate::Ok);
  assert(timedOutput.left == 180 && timedOutput.right == 0);
  assert(signal.read(3999, expired) == DeviationSide::Left && !expired);
  side = signal.read(4000, expired);
  assert(side == DeviationSide::OnRoute && expired);
  assert(timedFeedback.update(side, false, 4000) == FeedbackUpdate::Ok);
  assert(timedOutput.left == 0 && timedOutput.right == 0);
  assert(signal.read(4001, expired) == DeviationSide::OnRoute && !expired);
  signal.publish(DeviationSide::Right, 5000);
  assert(signal.read(5001, expired) == DeviationSide::Right && !expired);
  signal.publish(DeviationSide::Right, 7999);
  assert(signal.read(8000, expired) == DeviationSide::Right && !expired);
  signal.clear();
  assert(signal.read(8001, expired) == DeviationSide::OnRoute && !expired);
  signal.publish(DeviationSide::Unknown, 9000);
  assert(signal.read(9001, expired) == DeviationSide::Unknown && !expired);
  signal.publish(DeviationSide::Left, 10000);
  assert(signal.read(9999, expired) == DeviationSide::OnRoute && expired);

  const uint64_t wrap = 0x40000000ULL;
  signal.publish(DeviationSide::Left, wrap - 1000);
  assert(signal.read(wrap + 1999, expired) == DeviationSide::Left && !expired);
  assert(signal.read(wrap + 2000, expired) == DeviationSide::OnRoute && expired);
  assert(signal.read(wrap * 2 + 100, expired) == DeviationSide::OnRoute && !expired);
  NavigationSignal disabled(0);
  disabled.publish(DeviationSide::Left, 1000);
  assert(disabled.read(1001, expired) == DeviationSide::OnRoute && !expired);

  std::cout << "Testovi usklađivanja glasovnih vibracija su prošli.\n";
}
