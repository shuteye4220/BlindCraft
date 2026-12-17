// BlindCraft - reading keys from BlindCraft's own console window.
// SPDX-License-Identifier: MIT
//
// Used for the game setup menu before StarCraft starts, when the console is
// the window in front.
#pragma once

#include <deque>
#include <string>

#include "KeyboardHook.h"

namespace bc {

class ConsoleInput {
 public:
  ConsoleInput();
  // Waits up to `timeoutMs` for a key press. Returns false on timeout.
  bool poll(KeyEvent& out, unsigned timeoutMs);
  // Reads one typed line (UTF-8) with normal console editing, so the
  // screen reader echoes characters as usual. Returns false on Escape-only
  // or empty input.
  bool readLine(std::string& out);

 private:
  HANDLE in_ = nullptr;
  std::deque<KeyEvent> pending_;
};

} // namespace bc
