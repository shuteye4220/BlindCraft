// SPDX-License-Identifier: MIT
#include "MenuCombo.h"

namespace bc {

void MenuCombo::cancel() {
  if (stage_ == Stage::Closing || cancelled_) return;
  cancelled_ = true;
  movedFrom_.reset();
  scrolledFrom_.reset();
}

MenuCombo::Action MenuCombo::observe(uint64_t now, std::optional<int> parentSelection, std::optional<Popup> popup) {
  if (!popup && parentSelection && stage_ != Stage::Opening) {
    if (cancelled_ && *parentSelection == original_) return Action::Cancelled;
    if (stage_ != Stage::Closing) return Action::Failed;
    if (*parentSelection == destination()) return Action::Done;
    // The network lobby can close the popup before applying the new value.
    // An old or temporarily unavailable value is not confirmation of failure.
    return now < deadline_ ? Action::Wait : Action::Failed;
  }
  if (now >= deadline_)
    return cancelled_ && !popup && parentSelection == original_ ? Action::Cancelled : Action::Failed;
  if (!popup) return Action::Wait;
  if (stage_ == Stage::Closing) return Action::Wait;
  stage_ = Stage::Choosing;

  const int row = destination();
  if (row < 0 || row >= popup->count || popup->first < 0 || popup->first >= popup->count ||
      popup->visible <= 0) return Action::Wait;
  if (scrolledFrom_ && popup->first == *scrolledFrom_) return Action::Wait;
  if (popup->destinationVisible) {
    if (movedFrom_ == popup->first) {
      if (popup->highlighted != row) return Action::Wait;
      return Action::Release;
    }
    movedFrom_ = popup->first;
    return Action::Move;
  }
  if (row < popup->first || row - popup->first >= popup->visible) {
    scrolledFrom_ = popup->first;
    movedFrom_.reset();
    return row < popup->first ? Action::ScrollUp : Action::ScrollDown;
  }
  return Action::Wait;  // index is visible, but the geometry isn't safe yet
}

}  // namespace bc
