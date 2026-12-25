// BlindCraft - a rolling record of what just happened, for bug reports.
// SPDX-License-Identifier: MIT
//
// Everything spoken, every key BlindCraft handled, the orders it gave and
// what the units it was watching did, kept in memory for the last few
// minutes. Nothing is written anywhere until the player asks for a report
// (Ctrl+Shift+F2), so it costs nothing on disk and holds no chat text
// (chat keys go straight to StarCraft).
#pragma once

#include <cstdint>
#include <deque>
#include <string>

namespace bc {

class Journal {
 public:
  explicit Journal(size_t maxEntries = 4000) : max_(maxEntries) {}

  // `when` is a label for the moment (game time, say "12:34"); `kind` a
  // short word ("say", "key", "order", "unit"). A line identical to the
  // previous one within two seconds is counted instead of repeated.
  void add(uint64_t ms, const std::string& when, const std::string& kind, const std::string& text);

  // The entries of the last `windowMs`, oldest first, one per line:
  // "12:34 [-3.2s] key: Ctrl+Q", the seconds before `nowMs` in brackets.
  std::string text(uint64_t nowMs, uint64_t windowMs) const;

  size_t size() const { return entries_.size(); }
  void clear() { entries_.clear(); }

 private:
  struct Entry {
    uint64_t ms;
    std::string when, kind, text;
    int repeats = 1;
  };
  std::deque<Entry> entries_;
  size_t max_;
};

} // namespace bc
