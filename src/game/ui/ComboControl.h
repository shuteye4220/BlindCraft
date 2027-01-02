// BlindCraft - UI controller for StarCraft 1.16.1 native Combo controls.
// SPDX-License-Identifier: MIT
//
// Encapsulates the full lifecycle of a native combo box: contextual labeling,
// keyboard-driven selection (Scheme A: Up/Down/Left/Right/Home/End), popup
// drag/scroll driving through NativeInput (ClickOwner::Combo) + MenuCombo,
// atomic release ordering via KeyboardHook::commitNativeAction, deferred Tab
// replay, and live value refresh—without storing HWND or mutating MenuReader's
// private settle state.
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "../../core/MenuCombo.h"
#include "../../core/MenuLayout.h"
#include "../../core/NativeKeyPolicy.h"
#include "../../platform/NativeInput.h"
#include "MenuView.h"

namespace bc::uiControls {

class ComboControl {
 public:
  // Outcome of one ComboControl::advance() tick, returned to MenuReader so
  // MenuReader alone mutates its own shown/pending/item/frontCurrent state.
  struct StepResult {
    enum class Kind : uint8_t { Idle, InProgress, Done, Cancelled, Failed };
    Kind kind = Kind::Idle;
    uint32_t control = 0;
    std::vector<int> deferredTabs;
  };

  bool active() const { return active_.has_value(); }
  bool popupOpen() const { return popupOpen_; }

  // Generic keyboard policy needed for the current combo state.
  NativeKeyPolicy keyPolicy() const;

  // Resolves the contextual label for a combo using MenuLayout's schema/geometry.
  std::string label(const Context& ctx, const MenuView& v, const DialogControl& c) const;

  // Full screen-reader description of a combo control.
  std::string describe(const Context& ctx, const MenuView& v, const DialogControl& c) const;

  // Handles combo navigation/activation keys (Up/Down/Left/Right/Home/End/
  // Return/Space) when a combo is active or focused. Returns true if consumed.
  bool handleKey(Context& ctx, NativeInput& input, const MenuView& shown, size_t item, const KeyEvent& k);

  // Starts a combo selection transaction for arrow/Home/End input.
  void startChange(Context& ctx, NativeInput& input, const MenuView& shown, size_t item, uint16_t vk);

  // Handles Enter/Space on a combo (announces current value; never triggers OK).
  void activate(Context& ctx, const DialogControl& c) const;

  // Cancels an in-flight combo change (or queues Tab/Shift+Tab if already closing).
  void cancel(NativeInput& input, int tab, const std::function<void(int)>& immediateTab);

  // Advances an active combo transaction against read-only snapshots.
  StepResult advance(Context& ctx, NativeInput& input, const MenuView& shown, const MenuView& front);

  // Commits a prepared release atomically under KeyboardHook's mutex once the
  // main loop has drained queued keyboard events.
  void flushRelease(Context& ctx, NativeInput& input);

  // Refreshes the focused combo's committed value even while other lobby
  // controls are still animating, without leaking transient hover highlights.
  void refreshFocused(Context& ctx, DialogControl& focused, const DialogControl* live) const;

  // Prevents a transient open popup or unreadable current index from overwriting
  // the last committed combo value during MenuReader::update().
  static void preserveCommitted(const DialogControl& before, DialogControl& after);

  void reset();

 private:
  struct Transaction {
    uint32_t dialog = 0;
    uint32_t control = 0;
    MenuCombo transition;
    std::vector<int> tabs{};
  };

  StepResult finish(NativeInput& input, StepResult::Kind kind);
  static std::optional<MenuLayout::Point> rowCenter(const DialogControl& c, int index);

  std::optional<Transaction> active_;
  std::optional<MenuLayout::Point> pendingRelease_;
  bool popupOpen_ = false;
};

}  // namespace bc::uiControls
