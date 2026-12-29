#ifndef SMARTSTICK_ROUTE_CONFIRMATION_H
#define SMARTSTICK_ROUTE_CONFIRMATION_H

namespace smartstick {
namespace navigation {

enum class RouteConfirmationChange {
  None,
  Unconfirmed,
  Confirmed
};

class RouteConfirmation {
 public:
  void routeChecked(bool success) { confirmed_ = success; }

  RouteConfirmationChange update(bool hasRoute, bool backendConnected) {
    if (!backendConnected) confirmed_ = false;
    const bool unconfirmed = hasRoute && !confirmed_;
    RouteConfirmationChange change = RouteConfirmationChange::None;
    if (unconfirmed && !wasUnconfirmed_) {
      change = RouteConfirmationChange::Unconfirmed;
    } else if (wasUnconfirmed_ && hasRoute && confirmed_) {
      change = RouteConfirmationChange::Confirmed;
    }
    wasUnconfirmed_ = unconfirmed;
    return change;
  }

 private:
  bool confirmed_ = false;
  bool wasUnconfirmed_ = false;
};

}
}

#endif
