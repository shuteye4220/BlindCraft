// BlindCraft - bounded stall detector for BWAPI auto_menu on creation screens.
// SPDX-License-Identifier: MIT
#pragma once

#include <cstdint>
#include <optional>

#include "MenuLayout.h"

namespace bc {

// Watches creation screens of a StarCraft process launched in automatic
// Custom/Host mode and signals recovery if BWAPI stays stuck past kWaitMs.
// The LAN lobby can legitimately wait much longer, so only Create screens pass
// a non-empty screen value here.
class AutoMenuRecovery {
 public:
  // Records the current creation screen (std::nullopt when not on one).
  // Returns true once the same creation screen has persisted for >= kWaitMs.
  bool observe(uint64_t now, std::optional<Screen> screen) {
    if (screen != screen_) {
      screen_ = screen;
      since_ = now;
    }
    return screen_ && now - since_ >= kWaitMs;
  }

  void reset() { *this = {}; }
  static constexpr uint64_t kWaitMs = 3000;

 private:
  std::optional<Screen> screen_;
  uint64_t since_ = 0;
};

}  // namespace bc
