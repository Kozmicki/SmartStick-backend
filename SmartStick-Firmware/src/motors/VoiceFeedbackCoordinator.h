#ifndef SMARTSTICK_VOICE_FEEDBACK_COORDINATOR_H
#define SMARTSTICK_VOICE_FEEDBACK_COORDINATOR_H

#include <atomic>

#include "motors/VibrationManager.h"

namespace smartstick {
namespace motors {

enum class FeedbackRequest { None, Listening, Success, Failure };
enum class ListeningFeedback { Idle, Pending, Active, Done, Skipped, Cancelled, Failed };
enum class FeedbackUpdate { Ok, Skipped, OutputFailed };

class VoiceFeedbackCoordinator {
 public:
  explicit VoiceFeedbackCoordinator(VibrationManager& manager)
      : manager_(manager), pending_(FeedbackRequest::None),
        listening_(ListeningFeedback::Idle), listeningActive_(false) {}

  bool requestListening() {
    listening_ = ListeningFeedback::Pending;
    if (request(FeedbackRequest::Listening)) return true;
    listening_ = ListeningFeedback::Idle;
    return false;
  }

  bool requestOutcome(bool success) {
    return request(success ? FeedbackRequest::Success : FeedbackRequest::Failure);
  }

  ListeningFeedback listeningStatus() const { return listening_.load(); }
  void cancelListening() { listening_ = ListeningFeedback::Cancelled; }

  FeedbackUpdate update(navigation::DeviationSide side, bool navigationAlert,
                        uint32_t nowMs) {
    bool skipped = false;
    const FeedbackRequest requested = pending_.exchange(FeedbackRequest::None);
    if (requested == FeedbackRequest::Listening) {
      ListeningFeedback expected = ListeningFeedback::Pending;
      if (listening_.compare_exchange_strong(expected, ListeningFeedback::Active)) {
        listeningActive_ = manager_.startVoiceFeedback(
            VoiceFeedback::Listening, navigationAlert, nowMs);
        if (!listeningActive_) {
          expected = ListeningFeedback::Active;
          listening_.compare_exchange_strong(expected, ListeningFeedback::Skipped);
          skipped = true;
        }
      }
    } else if (requested != FeedbackRequest::None) {
      const VoiceFeedback feedback = requested == FeedbackRequest::Success
          ? VoiceFeedback::Success : VoiceFeedback::Failure;
      skipped = !manager_.startVoiceFeedback(feedback, navigationAlert, nowMs);
    }

    if (navigationAlert && manager_.voiceFeedbackActive()) skipped = true;
    if (listeningActive_ && listening_ == ListeningFeedback::Cancelled) {
      manager_.cancelVoiceFeedback();
    }
    if (!manager_.update(side, navigationAlert, nowMs)) {
      listening_ = ListeningFeedback::Failed;
      return FeedbackUpdate::OutputFailed;
    }
    if (listeningActive_ && !manager_.voiceFeedbackActive()) {
      ListeningFeedback expected = ListeningFeedback::Active;
      listening_.compare_exchange_strong(
          expected, navigationAlert ? ListeningFeedback::Skipped : ListeningFeedback::Done);
      skipped = skipped || navigationAlert;
      listeningActive_ = false;
    }
    return skipped ? FeedbackUpdate::Skipped : FeedbackUpdate::Ok;
  }

 private:
  bool request(FeedbackRequest request) {
    FeedbackRequest expected = FeedbackRequest::None;
    return pending_.compare_exchange_strong(expected, request);
  }

  VibrationManager& manager_;
  std::atomic<FeedbackRequest> pending_;
  std::atomic<ListeningFeedback> listening_;
  bool listeningActive_;
};

}
}

#endif
