// SPDX-License-Identifier: MIT
#include "NativeInput.h"

#include "../core/KeyCombo.h"

namespace bc {

bool NativeInput::clientPoint(HWND window, MenuLayout::Point p, POINT& out) {
  RECT client{};
  if (!window || !GetClientRect(window, &client) || client.right <= 0 || client.bottom <= 0) return false;
  out = {static_cast<LONG>(static_cast<int64_t>(p.x) * client.right / MenuLayout::kWidth),
         static_cast<LONG>(static_cast<int64_t>(p.y) * client.bottom / MenuLayout::kHeight)};
  return true;
}

bool NativeInput::postDrag(HWND window, MenuLayout::Point p, bool release) {
  POINT at{};
  if (!window || GetForegroundWindow() != window || p.x < 0 || p.x >= MenuLayout::kWidth || p.y < 0 ||
      p.y >= MenuLayout::kHeight || !clientPoint(window, p, at)) {
    return false;
  }
  return PostMessageW(window, release ? WM_LBUTTONUP : WM_MOUSEMOVE, release ? 0 : MK_LBUTTON,
                      MAKELPARAM(at.x, at.y)) != 0;
}

bool NativeInput::openNativeGameMenu(HWND window, bool inGame) {
  return inGame && window && GetForegroundWindow() == window && postNativeGameMenu(window);
}

bool NativeInput::postNativeGameMenu(HWND window) {
  const UINT scan = MapVirtualKeyW(vkey::F10, MAPVK_VK_TO_VSC);
  // Post ordinary WM_KEYDOWN/WM_KEYUP instead of SendInput so Windows does not
  // invoke its system-menu F10 handling and BlindCraft's physical F10 hook is
  // not re-entered. Both messages go to the exact same HWND.
  if (!window || !scan) return false;
  const LPARAM press = MAKELPARAM(1, scan);
  if (!PostMessageW(window, WM_KEYDOWN, vkey::F10, press)) return false;
  return PostMessageW(window, WM_KEYUP, vkey::F10, MAKELPARAM(1, scan | 0xC000)) != 0;
}

bool NativeInput::click(MenuLayout::Point p) {
  if (click_.step) return false;
  click_ = {p, 1, 0, nullptr, false, ClickOwner::General, 0};
  return true;
}

bool NativeInput::beginLockedClick(MenuLayout::Point p, HWND window, ClickOwner owner) {
  if (click_.step || owner == ClickOwner::None || !window || GetForegroundWindow() != window) return false;
  click_ = {p, 1, 0, window, true, owner, 0};
  return true;
}

void NativeInput::abortClick(ClickOwner expectedOwner) {
  if (expectedOwner != ClickOwner::None && click_.owner != expectedOwner) return;
  // Always pair a posted WM_LBUTTONDOWN with WM_LBUTTONUP even when interrupted
  // (including unlocked clicks whose target HWND was captured at step 2).
  // Aim off-control (-1, -1) so aborting never activates an unrelated widget.
  if (click_.target && click_.step == 3) PostMessageW(click_.target, WM_LBUTTONUP, 0, MAKELPARAM(-1, -1));
  click_ = {};
}

bool NativeInput::isLockedActive(ClickOwner owner, HWND expectedWindow) const {
  return click_.step != 0 && click_.locked && click_.owner == owner && click_.target != nullptr &&
         click_.target == expectedWindow && GetForegroundWindow() == click_.target;
}

bool NativeInput::dragLocked(ClickOwner owner, MenuLayout::Point p) const {
  return isLockedHolding(owner) && postDrag(click_.target, p, false);
}

bool NativeInput::releaseLocked(ClickOwner owner, MenuLayout::Point p) {
  if (!isLockedHolding(owner) || !postDrag(click_.target, p, true)) return false;
  click_ = {};
  return true;
}

void NativeInput::work(uint64_t nowMs, HWND fallbackWindow, bool holdRelease, bool passthrough) {
  if (!click_.step || nowMs < click_.atMs) return;
  if (holdRelease && click_.step == 3) return;
  const HWND window = click_.locked ? click_.target : fallbackWindow;
  if (click_.locked && (GetForegroundWindow() != window || passthrough)) {
    abortClick();
    return;
  }
  POINT point{};
  if (!clientPoint(window, click_.point, point)) {
    abortClick();
    return;
  }
  const LPARAM at = MAKELPARAM(point.x, point.y);
  bool posted = false;
  switch (click_.step) {
    case 1:
      posted = PostMessageW(window, WM_MOUSEMOVE, 0, at) != 0;
      break;
    case 2:
      posted = PostMessageW(window, WM_LBUTTONDOWN, MK_LBUTTON, at) != 0;
      if (posted) {
        click_.target = window;  // pin target for step 3 and abortClick()
        click_.downAt = at;
      }
      break;
    default:
      if (window == click_.target && at == click_.downAt && PostMessageW(window, WM_LBUTTONUP, 0, at)) click_ = {};
      else abortClick();
      return;
  }
  if (!posted) {
    abortClick();
    return;
  }
  ++click_.step;
  click_.atMs = nowMs + kClickStepMs;
}

}  // namespace bc
