// SPDX-License-Identifier: MIT
#include "KeyboardHook.h"

namespace bc {

KeyboardHook* KeyboardHook::instance_ = nullptr;

namespace {
constexpr size_t kMaxQueued = 256;

bool isModifier(DWORD vk) {
  switch (vk) {
    case VK_SHIFT: case VK_LSHIFT: case VK_RSHIFT:
    case VK_CONTROL: case VK_LCONTROL: case VK_RCONTROL:
    case VK_MENU: case VK_LMENU: case VK_RMENU:
    case VK_LWIN: case VK_RWIN: case VK_APPS:
    case VK_CAPITAL: case VK_NUMLOCK: case VK_SCROLL:
      return true;
    default:
      return false;
  }
}

bool down(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }
}  // namespace

bool KeyboardHook::start() {
  if (started_.load()) return true;
  instance_ = this;
  started_.store(true);
  thread_ = std::thread([this] { threadMain(); });
  // Wait briefly for the hook thread to report in.
  for (int i = 0; i < 200 && threadId_.load() == 0; ++i) Sleep(5);
  return threadId_.load() != 0;
}

void KeyboardHook::stop() {
  if (!started_.exchange(false)) return;
  DWORD id = threadId_.load();
  if (id) PostThreadMessageW(id, WM_QUIT, 0, 0);
  if (thread_.joinable()) thread_.join();
  threadId_.store(0);
  instance_ = nullptr;
}

void KeyboardHook::threadMain() {
  MSG msg;
  PeekMessageW(&msg, nullptr, WM_USER, WM_USER, PM_NOREMOVE);  // create the queue
  HHOOK hook = SetWindowsHookExW(WH_KEYBOARD_LL, &KeyboardHook::hookProc,
                                 GetModuleHandleW(nullptr), 0);
  if (!hook) {
    started_.store(false);
    return;
  }
  threadId_.store(GetCurrentThreadId());
  while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  UnhookWindowsHookEx(hook);
}

LRESULT CALLBACK KeyboardHook::hookProc(int code, WPARAM wParam, LPARAM lParam) {
  if (code == HC_ACTION && instance_) {
    const auto* k = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lParam);
    if (instance_->handle(wParam, *k)) return 1;  // consumed
  }
  return CallNextHookEx(nullptr, code, wParam, lParam);
}

void KeyboardHook::push(const KeyEvent& e) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (queue_.size() >= kMaxQueued) queue_.pop_front();
  queue_.push_back(e);
}

void KeyboardHook::typeKey(uint16_t vk) {
  INPUT in[2] = {};
  in[0].type = in[1].type = INPUT_KEYBOARD;
  in[0].ki.wVk = in[1].ki.wVk = vk;
  in[1].ki.dwFlags = KEYEVENTF_KEYUP;
  SendInput(2, in, sizeof(INPUT));
}

void KeyboardHook::setExtraAltKeys(const std::array<bool, 256>& vks) {
  for (size_t vk = 0; vk < 256; ++vk) {
    // Never swallow Windows task switching or window close shortcuts.
    const bool allow = vks[vk] && vk != VK_TAB && vk != VK_F4;
    extraAltKeys_[vk].store(allow, std::memory_order_relaxed);
  }
}

bool KeyboardHook::poll(KeyEvent& out) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (queue_.empty()) return false;
  out = queue_.front();
  queue_.pop_front();
  return true;
}

bool KeyboardHook::handle(WPARAM msg, const KBDLLHOOKSTRUCT& k) {
  const DWORD vk = k.vkCode & 0xFF;
  const bool isDown = (msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN);
  const bool isUp = (msg == WM_KEYUP || msg == WM_SYSKEYUP);

  if (isUp) {
    held_[vk] = false;
    // A key whose press we swallowed has its release swallowed too, even if
    // focus moved meanwhile, so StarCraft never sees half a keystroke.
    if (swallowedDown_[vk]) {
      swallowedDown_[vk] = false;
      return true;
    }
    return false;
  }
  if (!isDown) return false;
  const bool repeat = held_[vk];
  held_[vk] = true;

  // Synthetic input (screen-reader keystrokes, macros) is left alone.
  if (k.flags & LLKHF_INJECTED) return false;
  HWND game = gameWindow_.load();
  if (!game || GetForegroundWindow() != game) return false;
  if (isModifier(vk)) return false;

  const bool ctrl = down(VK_CONTROL), shift = down(VK_SHIFT);
  const bool alt = (k.flags & LLKHF_ALTDOWN) != 0;

  KeyEvent e;
  e.vk = static_cast<uint16_t>(vk);
  e.ctrl = ctrl;
  e.shift = shift;
  e.repeat = repeat;

  // BlindCraft's own setup menu is open over StarCraft's menus: it gets
  // every key, so nothing clicks around in StarCraft behind it.
  if (captureAll_.load() && !alt) {
    push(e);
    swallowedDown_[vk] = true;
    return true;
  }
  if (!inGame_.load()) {
    // At StarCraft's menus only F9 (open BlindCraft's game setup) is ours.
    if (vk == VK_F9 && !repeat) {
      push(e);
      swallowedDown_[vk] = true;
      return true;
    }
    return false;
  }

  // Chat line open: everything goes to StarCraft until Enter or Esc.
  if (chat_.load()) {
    if (vk == VK_RETURN || vk == VK_ESCAPE) {
      chat_.store(false);
      KeyEvent t;
      t.kind = KeyEvent::Kind::ChatEnded;
      push(t);
    }
    return false;
  }

  if (vk == VK_F11 && !repeat) {
    const bool now = !passthrough_.load();
    passthrough_.store(now);
    KeyEvent t;
    t.kind = now ? KeyEvent::Kind::PassthroughOn : KeyEvent::Kind::PassthroughOff;
    push(t);
    swallowedDown_[vk] = true;
    return true;
  }
  if (passthrough_.load()) return false;

  // Alt shortcuts stay StarCraft's and Windows's (Alt+Tab, Alt+F4, Alt+X...)
  // except the Sound RTS shortcuts and any custom Alt triggers configured in KeyMap.
  if (alt) {
    const bool extraAlt = extraAltKeys_[vk].load(std::memory_order_relaxed);
    const bool ours = rts_.load() && (extraAlt || vk == 'R' || vk == 'G' || vk == 'E' || vk == 'D' ||
                                      vk == 'S' || vk == 'W' || vk == VK_PRIOR || vk == VK_NEXT);
    if (!ours) return false;
    e.alt = true;
    push(e);
    swallowedDown_[vk] = true;
    return true;
  }
  if (vk == VK_SNAPSHOT) return false;

  if (rts_.load() && vk == VK_F7 && !repeat) {
    chat_.store(true);
    KeyEvent t;
    t.kind = KeyEvent::Kind::ChatStarted;
    t.vk = VK_F7;  // the game loop presses Enter in StarCraft to open its chat line
    push(t);
    swallowedDown_[vk] = true;
    return true;
  }
  if (!rts_.load() && vk == VK_RETURN && shift && !ctrl) {
    chat_.store(true);
    KeyEvent t;
    t.kind = KeyEvent::Kind::ChatStarted;
    push(t);
    // StarCraft opens chat on Enter; hand it a plain Enter by passing this on.
    return false;
  }

  push(e);
  swallowedDown_[vk] = true;
  return true;
}

} // namespace bc
