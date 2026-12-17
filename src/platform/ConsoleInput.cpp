// SPDX-License-Identifier: MIT
#include "ConsoleInput.h"

namespace bc {

ConsoleInput::ConsoleInput() {
  in_ = GetStdHandle(STD_INPUT_HANDLE);
  DWORD mode = 0;
  if (in_ && GetConsoleMode(in_, &mode)) {
    // Raw keys: no line editing, no echo, no Ctrl+C handling.
    SetConsoleMode(in_, (mode & ~(ENABLE_LINE_INPUT | ENABLE_ECHO_INPUT | ENABLE_PROCESSED_INPUT)) |
                            ENABLE_EXTENDED_FLAGS);
  }
}

bool ConsoleInput::poll(KeyEvent& out, unsigned timeoutMs) {
  if (pending_.empty()) {
    if (!in_ || in_ == INVALID_HANDLE_VALUE) {
      Sleep(timeoutMs);
      return false;
    }
    if (WaitForSingleObject(in_, timeoutMs) != WAIT_OBJECT_0) return false;
    INPUT_RECORD rec[32];
    DWORD n = 0;
    if (!ReadConsoleInputW(in_, rec, 32, &n)) return false;
    for (DWORD i = 0; i < n; ++i) {
      if (rec[i].EventType != KEY_EVENT || !rec[i].Event.KeyEvent.bKeyDown) continue;
      const auto& k = rec[i].Event.KeyEvent;
      const WORD vk = k.wVirtualKeyCode;
      if (vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU || vk == 0) continue;
      KeyEvent e;
      e.vk = vk;
      e.ctrl = (k.dwControlKeyState & (LEFT_CTRL_PRESSED | RIGHT_CTRL_PRESSED)) != 0;
      e.shift = (k.dwControlKeyState & SHIFT_PRESSED) != 0;
      e.alt = (k.dwControlKeyState & (LEFT_ALT_PRESSED | RIGHT_ALT_PRESSED)) != 0;
      if (pending_.size() < 64) pending_.push_back(e);
    }
  }
  if (pending_.empty()) return false;
  out = pending_.front();
  pending_.pop_front();
  return true;
}

} // namespace bc
