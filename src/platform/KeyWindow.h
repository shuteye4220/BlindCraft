// BlindCraft - the small window that takes keys for menus outside a match.
// SPDX-License-Identifier: MIT
//
// Menus used to read keys from the console window. With NVDA, each Up or
// Down arrow in a console also makes the screen reader read the console
// line ("blank"). This plain window has nothing in it for a screen reader to
// read, so only BlindCraft speaks. Typed text (folder paths) goes into a
// normal edit box, which screen readers handle as usual.
//
// Keys typed into the console window still work as a fallback.
#pragma once

#include <deque>
#include <string>

#include "ConsoleInput.h"
#include "KeyboardHook.h"
#include "Win.h"

namespace bc {

class KeyWindow {
 public:
  KeyWindow() = default;
  ~KeyWindow();
  KeyWindow(const KeyWindow&) = delete;
  KeyWindow& operator=(const KeyWindow&) = delete;

  // Creates and focuses the window. Returns false if it couldn't (keys then
  // come from the console only).
  bool create(const std::wstring& title);
  void setTitle(const std::wstring& title);
  void focus();

  // Waits up to `timeoutMs` for a key from the window or the console,
  // handling window messages meanwhile. Closing the window reads as Escape.
  bool poll(KeyEvent& out, unsigned timeoutMs);
  // Shows an edit box, waits for Enter (true) or Escape (false).
  bool readLine(std::string& out);
  // Handles pending window messages without waiting (call regularly while
  // a game runs, so Windows doesn't mark the window "not responding").
  void pump();

 private:
  static LRESULT CALLBACK wndProc(HWND w, UINT msg, WPARAM wp, LPARAM lp);
  static LRESULT CALLBACK editProc(HWND w, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref);
  HWND hwnd_ = nullptr;
  HWND edit_ = nullptr;
  int editResult_ = 0;  // 0 typing, 1 Enter, -1 Escape
  std::deque<KeyEvent> keys_;
  ConsoleInput console_;
};

} // namespace bc
