// BlindCraft - bounded single-attempt timer for focusing a native edit field.
// SPDX-License-Identifier: MIT
#pragma once

#include <cstdint>

namespace bc {

// Ensures BlindCraft attempts at most one focus click per continuous focus
// opportunity (rather than re-clicking every frame) and detects timeout cleanly.
class MenuFocusAttempt {
 public:
  bool canStart() const { return !attempted_; }
  void begin(uint64_t now, bool posted) {
    attempted_ = true;
    deadline_ = posted ? now + 500 : 0;
  }
  bool timedOut(uint64_t now) {
    if (!deadline_ || now < deadline_) return false;
    deadline_ = 0;
    return true;
  }
  void reset() { *this = {}; }

 private:
  bool attempted_ = false;
  uint64_t deadline_ = 0;
};

}  // namespace bc
