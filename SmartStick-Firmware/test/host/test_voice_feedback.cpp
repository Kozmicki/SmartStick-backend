#include "motors/VoiceFeedbackCoordinator.h"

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
  std::cout << "Testovi usklađivanja glasovnih vibracija su prošli.\n";
}
