// BlindCraft - circular cursor navigation for menu control lists.
// SPDX-License-Identifier: MIT
//
// Separated from MenuLayout so logical pixel geometry and StarCraft screen
// schemas stay distinct from generic circular cursor stepping.
#pragma once

#include <cstddef>

namespace bc {

// Result of replaying one or more relative cursor steps through a control list.
struct CursorMove {
  size_t index = 0;
  bool wrapped = false;
};

// Replays relative moves (+1 forward, -1 backward) in order, skipping items
// rejected by `usable(index)`. Reports wrapping based on the final step, which
// is the step announced when deferred Tab presses are replayed together.
template <typename Directions, typename Usable>
CursorMove moveCursor(size_t size, size_t at, const Directions& directions, Usable usable) {
  CursorMove result{at, false};
  if (!size) return result;
  for (const int dir : directions) {
    const size_t before = result.index;
    for (size_t tries = 0; tries < size; ++tries) {
      result.index = (result.index + (dir > 0 ? 1 : size - 1)) % size;
      if (usable(result.index)) break;
    }
    result.wrapped = dir > 0 ? result.index <= before : result.index >= before;
  }
  return result;
}

}  // namespace bc
