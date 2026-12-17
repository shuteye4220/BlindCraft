// SPDX-License-Identifier: MIT
#include "KeyWindow.h"

#include <commctrl.h>

#include <algorithm>

namespace bc {

namespace {
const wchar_t* kClass = L"BlindCraftKeys";
constexpr size_t kMaxKeys = 64;
}  // namespace

KeyWindow::~KeyWindow() {
  if (hwnd_) DestroyWindow(hwnd_);
}

bool KeyWindow::create(const std::wstring& title) {
  WNDCLASSEXW wc{};
  wc.cbSize = sizeof(wc);
  wc.lpfnWndProc = &KeyWindow::wndProc;
  wc.hInstance = GetModuleHandleW(nullptr);
  wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
  wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
  wc.lpszClassName = kClass;
  RegisterClassExW(&wc);  // fails harmlessly if already registered
  hwnd_ = CreateWindowExW(0, kClass, title.c_str(), WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 480,
                          160, nullptr, nullptr, wc.hInstance, this);
  if (!hwnd_) return false;
  ShowWindow(hwnd_, SW_SHOWNORMAL);
  focus();
  return true;
}

void KeyWindow::setTitle(const std::wstring& title) {
  if (hwnd_) SetWindowTextW(hwnd_, title.c_str());
}

void KeyWindow::focus() {
  if (!hwnd_) return;
  SetForegroundWindow(hwnd_);
  SetFocus(edit_ ? edit_ : hwnd_);
}

LRESULT CALLBACK KeyWindow::wndProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
  if (msg == WM_NCCREATE) {
    auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
    SetWindowLongPtrW(w, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
  }
  auto* self = reinterpret_cast<KeyWindow*>(GetWindowLongPtrW(w, GWLP_USERDATA));
  switch (msg) {
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN: {
      const WORD vk = static_cast<WORD>(wp);
      const bool alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
      if (alt || vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU) break;  // Alt+F4, Alt+Tab etc.
      if (self && self->keys_.size() < kMaxKeys) {
        KeyEvent e;
        e.vk = vk;
        e.ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        e.shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        e.repeat = (lp & (1 << 30)) != 0;
        self->keys_.push_back(e);
      }
      return 0;
    }
    case WM_SETFOCUS:
      if (self && self->edit_) SetFocus(self->edit_);
      return 0;
    case WM_SIZE:
      if (self && self->edit_) MoveWindow(self->edit_, 8, 8, LOWORD(lp) - 16, 28, TRUE);
      return 0;
    case WM_CLOSE:
      // Closing the window means "go back / quit", like Escape.
      if (self) {
        if (self->edit_) self->editResult_ = -1;
        KeyEvent e;
        e.vk = VK_ESCAPE;
        self->keys_.push_back(e);
      }
      return 0;
    default: break;
  }
  return DefWindowProcW(w, msg, wp, lp);
}

LRESULT CALLBACK KeyWindow::editProc(HWND w, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR ref) {
  auto* self = reinterpret_cast<KeyWindow*>(ref);
  if (msg == WM_KEYDOWN && (wp == VK_RETURN || wp == VK_ESCAPE)) {
    self->editResult_ = wp == VK_RETURN ? 1 : -1;
    return 0;
  }
  if (msg == WM_CHAR && (wp == L'\r' || wp == 27)) return 0;  // no beep
  if (msg == WM_GETDLGCODE) return DLGC_WANTALLKEYS;
  return DefSubclassProc(w, msg, wp, lp);
}

void KeyWindow::pump() {
  MSG m;
  while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
    TranslateMessage(&m);
    DispatchMessageW(&m);
  }
}

bool KeyWindow::poll(KeyEvent& out, unsigned timeoutMs) {
  const DWORD start = GetTickCount();
  for (;;) {
    pump();
    if (!keys_.empty()) {
      out = keys_.front();
      keys_.pop_front();
      return true;
    }
    // The console still works as a fallback; check it without blocking.
    if (console_.poll(out, 0)) return true;
    const DWORD elapsed = GetTickCount() - start;
    if (elapsed >= timeoutMs) return false;
    MsgWaitForMultipleObjects(0, nullptr, FALSE, std::min<DWORD>(timeoutMs - elapsed, 50), QS_ALLINPUT);
  }
}

bool KeyWindow::readLine(std::string& out) {
  out.clear();
  if (!hwnd_) return console_.readLine(out);
  RECT rc;
  GetClientRect(hwnd_, &rc);
  edit_ = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 8, 8,
                          rc.right - 16, 28, hwnd_, nullptr, GetModuleHandleW(nullptr), nullptr);
  if (!edit_) return console_.readLine(out);
  SendMessageW(edit_, EM_LIMITTEXT, 260, 0);
  SetWindowSubclass(edit_, &KeyWindow::editProc, 1, reinterpret_cast<DWORD_PTR>(this));
  editResult_ = 0;
  focus();
  while (editResult_ == 0) {
    MSG m;
    if (GetMessageW(&m, nullptr, 0, 0) <= 0) {
      editResult_ = -1;
      break;
    }
    TranslateMessage(&m);
    DispatchMessageW(&m);
  }
  wchar_t buf[300] = {};
  GetWindowTextW(edit_, buf, 300);
  RemoveWindowSubclass(edit_, &KeyWindow::editProc, 1);
  DestroyWindow(edit_);
  edit_ = nullptr;
  keys_.clear();  // drop the Enter/Escape that ended typing
  focus();
  if (editResult_ != 1) return false;
  out = narrow(buf);
  return !out.empty();
}

} // namespace bc
