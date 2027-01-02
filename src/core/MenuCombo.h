// BlindCraft - pure state machine for driving a StarCraft 1.16.1 native combo.
// SPDX-License-Identifier: MIT
#pragma once

#include <cstdint>
#include <optional>

namespace bc {

// The timed, platform-independent part of a native combo change, separate from
// memory polling and Win32 mouse messaging. Advance only with fresh snapshots.
class MenuCombo {
 public:
  // Snapshot of the currently open combo popup geometry and highlight.
  struct Popup {
    int first, visible, count, highlighted;
    bool destinationVisible;
  };

  // Next action requested by the state machine.
  enum class Action { Wait, Move, ScrollUp, ScrollDown, Release, Done, Cancelled, Failed };

  MenuCombo(int target, int original, uint64_t now) : target_(target), original_(original), deadline_(now + 1500) {}

  // Row index currently targeted (reverts to `original_` once cancelled).
  int destination() const { return cancelled_ ? original_ : target_; }
  // Requests cancellation back to `original_` unless the release was already posted.
  void cancel();
  bool cancelled() const { return cancelled_; }
  bool closing() const { return stage_ == Stage::Closing; }
  // Call only after the platform layer has successfully posted WM_LBUTTONUP.
  void released() { stage_ = Stage::Closing; }

  // Advances the transaction using the latest observation. `parentSelection`
  // is present only when the combo popup is closed and the parent dialog is in
  // front. Never requests Release until the target row's native highlight is
  // confirmed in StarCraft's memory.
  Action observe(uint64_t now, std::optional<int> parentSelection, std::optional<Popup> popup);

 private:
  enum class Stage { Opening, Choosing, Closing };
  int target_;
  int original_;
  uint64_t deadline_;
  Stage stage_ = Stage::Opening;
  bool cancelled_ = false;
  std::optional<int> movedFrom_;
  std::optional<int> scrolledFrom_;
};

}  // namespace bc
