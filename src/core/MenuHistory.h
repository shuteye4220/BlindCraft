// BlindCraft - anchored speech cursor over a bounded native chat history list.
// SPDX-License-Identifier: MIT
#pragma once

#include <algorithm>
#include <optional>
#include <string>
#include <vector>

namespace bc {

// Tracks a reading position over StarCraft's bounded lobby chat list. When
// unset, the cursor follows the newest row; while browsing older lines, it
// stays anchored across appends and front evictions via suffix/prefix overlap.
class MenuHistory {
 public:
  // Updates stored rows while preserving the browsed line across evictions.
  void update(const std::vector<std::string>& rows) {
    if (rows == rows_) return;
    if (cursor_ && !rows.empty()) {
      // Match the longest old suffix against the new prefix rather than
      // searching individual strings, because identical messages can repeat.
      size_t shared = std::min(rows_.size(), rows.size());
      while (shared && !std::equal(rows_.end() - shared, rows_.end(), rows.begin())) --shared;
      const size_t removed = rows_.size() - shared;
      *cursor_ = *cursor_ < removed ? 0 : *cursor_ - removed;
    } else if (rows.empty()) {
      cursor_.reset();
    }
    rows_ = rows;
  }

  // Moves one line older (`older == true`) or newer (`older == false`).
  // Reaching the newest line returns to live-follow mode (`cursor_` unset).
  void move(bool older) {
    const auto at = position();
    if (!at) return;
    if (older && *at > 0) cursor_ = *at - 1;
    if (!older) {
      if (*at + 1 < rows_.size() - 1) cursor_ = *at + 1;
      else cursor_.reset();
    }
  }

  size_t size() const { return rows_.size(); }
  std::optional<size_t> position() const {
    if (rows_.empty()) return std::nullopt;
    return cursor_.value_or(rows_.size() - 1);
  }
  const std::string& row(size_t at) const { return rows_[at]; }

 private:
  std::vector<std::string> rows_;
  std::optional<size_t> cursor_;
};

}  // namespace bc
