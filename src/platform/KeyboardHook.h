// BlindCraft - keyboard input that StarCraft does not also receive.
// SPDX-License-Identifier: MIT
//
// The old mod read keys StarCraft also saw, so pressing A for "attack" also
// triggered StarCraft's own A hotkey. BlindCraft installs a low-level
// keyboard hook and *consumes* key presses while a game is running and the
// StarCraft window is in front. Exceptions that always reach the game:
//   - modifier keys on their own, the Windows key, Alt combinations
//     (Alt+Tab, Alt+F4, Alt+Enter), F10 (StarCraft's game menu)
//   - everything while "keyboard to StarCraft" is on (F11 toggles it)
//   - chat: Shift+Enter opens StarCraft's chat line and every key goes to
//     StarCraft until the message is sent (Enter) or cancelled (Esc).
// Outside a match (StarCraft's menus) only F9 is taken, to open BlindCraft's
// game setup; while that setup is open it takes every key.
//
// Privacy: the hook looks at a key only when the StarCraft window is the
// foreground window; otherwise it hands the key on untouched. Keys are never
// logged or stored beyond a short in-memory queue for the game loop.
#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <deque>
#include <mutex>
#include <thread>

#include "Win.h"

namespace bc {

struct KeyEvent {
  enum class Kind : uint8_t { Key, PassthroughOn, PassthroughOff, ChatStarted, ChatEnded };
  Kind kind = Kind::Key;
  uint16_t vk = 0;
  bool ctrl = false, shift = false, alt = false;
  bool repeat = false;  // auto-repeat of a held key
};

class KeyboardHook {
 public:
  KeyboardHook() {
    // Explicit zero-initialization for strict C++17 MSVC /permissive- portability
    // (prior to C++20 P0883R2, std::atomic default construction does not zero-init).
    for (auto& key : extraAltKeys_) key.store(false, std::memory_order_relaxed);
  }
  ~KeyboardHook() { stop(); }
  KeyboardHook(const KeyboardHook&) = delete;
  KeyboardHook& operator=(const KeyboardHook&) = delete;

  bool start();
  void stop();

  // Set by the game loop: consume keys only while a match is running.
  void setInGame(bool v) { inGame_.store(v); }
  void setGameWindow(HWND w) { gameWindow_.store(w); }
  // While BlindCraft's setup menu is open over StarCraft, take every key.
  void setCaptureAll(bool v) { captureAll_.store(v); }
  // Sound RTS controls (the default): F7 opens chat, Shift+Enter is ours,
  // and a few Alt shortcuts belong to BlindCraft. Classic: Shift+Enter chats.
  void setRtsControls(bool v) { rts_.store(v); }
  // Registers extra Alt+<vk> combinations to capture while Sound RTS controls
  // are active (populated dynamically from KeyMap triggers). OS-critical keys
  // (Alt+Tab, Alt+F4) are always excluded so system navigation never breaks.
  void setExtraAltKeys(const std::array<bool, 256>& vks);
  // Presses a key in StarCraft as if typed (the hook lets it through).
  static void typeKey(uint16_t vk);
  bool passthrough() const { return passthrough_.load(); }
  void setPassthrough(bool v) { passthrough_.store(v); }

  bool poll(KeyEvent& out);

 private:
  static LRESULT CALLBACK hookProc(int code, WPARAM wParam, LPARAM lParam);
  bool handle(WPARAM msg, const KBDLLHOOKSTRUCT& k);  // true = swallow
  void push(const KeyEvent& e);
  void threadMain();

  std::thread thread_;
  std::atomic<DWORD> threadId_{0};
  std::atomic<bool> started_{false};
  std::atomic<bool> inGame_{false};
  std::atomic<HWND> gameWindow_{nullptr};
  std::atomic<bool> passthrough_{false};
  std::atomic<bool> chat_{false};
  std::atomic<bool> captureAll_{false};
  std::atomic<bool> rts_{true};
  // Direct lock-free lookup table (one flag per virtual-key code 0..255) of
  // extra Alt+<vk> shortcuts to capture in RTS mode.
  std::atomic<bool> extraAltKeys_[256];
  bool swallowedDown_[256] = {};  // touched only on the hook thread
  bool held_[256] = {};           // for auto-repeat detection, hook thread only
  std::mutex mutex_;
  std::deque<KeyEvent> queue_;

  static KeyboardHook* instance_;
};

} // namespace bc
