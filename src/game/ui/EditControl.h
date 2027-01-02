// BlindCraft - UI controller for StarCraft 1.16.1 native Edit fields.
// SPDX-License-Identifier: MIT
//
// Confirms StarCraft's native edit activation flag (0x40000000) via a bounded
// single focus click through NativeInput (ClickOwner::Edit) before allowing
// typing keys to pass through, and speaks incremental text changes.
#pragma once

#include <string>

#include "../../core/MenuFocusAttempt.h"
#include "../../core/NativeKeyPolicy.h"
#include "../../platform/NativeInput.h"
#include "MenuView.h"

namespace bc::uiControls {

class EditControl {
 public:
  // True when `c` is an enabled StarCraft text input box.
  static bool isEditableField(const DialogControl& c);

  bool active() const { return active_; }

  // Returns focusBlocked() until StarCraft confirms editActive(), then either
  // scopedPageNavMenuOnly() (for lobby chat edit) or typing().
  NativeKeyPolicy keyPolicy(bool isLobbyChatEdit) const;

  // Context-sensitive F1 help key for the edit field's current state.
  const char* helpKey(bool isLobbyChatEdit) const;

  std::string describe(const Context& ctx, const DialogControl& c) const;

  // Checks native editActive() and schedules at most one safe focus click.
  void sync(Context& ctx, NativeInput& input, const MenuView& shown, size_t item, const MenuView& live);

  // Announces characters typed or deleted when `after.text != before.text`.
  void speakChange(Context& ctx, const DialogControl& before, const DialogControl& after) const;

  void reset();

 private:
  bool active_ = false;  // from latest live snapshot, not the settled speech snapshot
  MenuFocusAttempt attempt_;
};

}  // namespace bc::uiControls
