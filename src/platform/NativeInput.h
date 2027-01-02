// BlindCraft - centralized Win32 window messaging for StarCraft's native UI.
// SPDX-License-Identifier: MIT
//
// Owns every Win32 PostMessageW / foreground check / coordinate-scaling call
// directed at the StarCraft window (clicks, combo drags/releases, and F10
// native game menu), keeping KeyboardHook and the UI control classes free of
// raw Win32 window handles and mouse-state internals.
#pragma once

#include <cstdint>

#include "../core/MenuLayout.h"
#include "Win.h"

namespace bc {

class NativeInput {
 public:
  // Identifies which UI subsystem owns an in-flight synthetic mouse click so
  // one control (e.g. EditControl) never aborts another control's click.
  enum class ClickOwner : uint8_t { None, General, Combo, Edit };

  // Delay between MOUSEMOVE, LBUTTONDOWN, and LBUTTONUP steps (ms).
  static constexpr uint64_t kClickStepMs = 50;

  // Scales a logical 640x480 StarCraft coordinate into `window`'s current client
  // area (handling BWAPI's stretched window mode). Returns false if invalid.
  static bool clientPoint(HWND window, MenuLayout::Point p, POINT& out);

  // Posts one ordinary F10 key-down/key-up pair to `window` when `inGame` is
  // true and `window` is foreground, bypassing BlindCraft's physical F10 hook.
  static bool openNativeGameMenu(HWND window, bool inGame);
  // Low-level helper used by openNativeGameMenu and unit tests.
  static bool postNativeGameMenu(HWND window);

  // Schedules an ordinary 3-step mouse click (move -> down -> up) at logical `p`.
  // The target HWND is resolved from `fallbackWindow` in work() and remembered
  // once WM_LBUTTONDOWN is sent so abortClick() always pairs WM_LBUTTONUP.
  bool click(MenuLayout::Point p);

  // Schedules a foreground-locked 3-step mouse click owned by `owner` on
  // `window`. Fails if another click is busy, `owner` is None, `window` is
  // null, or `window` is not currently the foreground window.
  bool beginLockedClick(MenuLayout::Point p, HWND window, ClickOwner owner);

  // Aborts the active click. If `expectedOwner != None`, ignores clicks owned
  // by other subsystems. Whenever WM_LBUTTONDOWN was already posted (step 3),
  // ALWAYS pairs it with an off-control WM_LBUTTONUP (-1, -1) on the exact
  // target window so the button never sticks—even for unlocked clicks.
  void abortClick(ClickOwner expectedOwner = ClickOwner::None);

  // Advances the scheduled click by one step if `nowMs >= atMs`. Uses
  // `fallbackWindow` for unlocked clicks. When `holdRelease` is true, pauses
  // at step 3 so ComboControl can drag and verify native highlight first.
  void work(uint64_t nowMs, HWND fallbackWindow, bool holdRelease, bool passthrough);

  bool busy() const { return click_.step != 0; }
  bool hasLockedClick() const { return click_.step != 0 && click_.locked; }
  bool hasOwner(ClickOwner owner) const { return click_.step != 0 && click_.owner == owner; }

  // True when a locked click is ready for its next step and should trigger an
  // early dialog poll before the regular 30/100 ms polling interval.
  bool needsEarlyPoll(uint64_t nowMs, bool holdRelease) const {
    return click_.step != 0 && click_.locked && (!holdRelease || click_.step != 3) && nowMs >= click_.atMs;
  }

  // True while `owner` holds a locked click on `expectedWindow` and that
  // window is still the foreground window.
  bool isLockedActive(ClickOwner owner, HWND expectedWindow) const;

  // True while `owner` is preparing a locked click before WM_LBUTTONDOWN (steps 1..2).
  bool isLockedPreparing(ClickOwner owner) const {
    return click_.locked && click_.owner == owner && (click_.step == 1 || click_.step == 2);
  }

  // True while `owner` is preparing a locked click aimed at exact point `p`.
  bool isLockedPreparingAt(ClickOwner owner, MenuLayout::Point p) const {
    return isLockedPreparing(owner) && click_.point == p;
  }

  // True while `owner` has a locked click (any step 1..3) aimed at exact point `p`.
  bool isLockedTargeting(ClickOwner owner, MenuLayout::Point p) const {
    return click_.step != 0 && click_.locked && click_.owner == owner && click_.point == p;
  }

  // True while `owner` has posted WM_LBUTTONDOWN and is holding at step 3.
  bool isLockedHolding(ClickOwner owner) const {
    return click_.locked && click_.owner == owner && click_.step == 3;
  }

  // Posts WM_MOUSEMOVE with MK_LBUTTON to the locked window while `owner` is
  // holding step 3 and the window remains foreground.
  bool dragLocked(ClickOwner owner, MenuLayout::Point p) const;

  // Posts WM_LBUTTONUP at `p` to the locked window while `owner` is holding
  // step 3 and the window remains foreground, clearing click state on success.
  // Safe inside KeyboardHook::commitNativeAction() because it never re-enters
  // KeyboardHook.
  bool releaseLocked(ClickOwner owner, MenuLayout::Point p);

 private:
  static bool postDrag(HWND window, MenuLayout::Point p, bool release);

  struct Click {
    MenuLayout::Point point{};
    int step = 0;  // 0: idle, 1: move, 2: down, 3: up
    uint64_t atMs = 0;
    HWND target = nullptr;  // locked HWND, or fallback HWND captured at step 2
    bool locked = false;
    ClickOwner owner = ClickOwner::None;
    LPARAM downAt = 0;
  } click_;
};

}  // namespace bc
