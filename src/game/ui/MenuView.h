// BlindCraft - shared native-dialog snapshot and text helpers for uiControls.
// SPDX-License-Identifier: MIT
#pragma once

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <string>
#include <vector>

#include "../../core/MenuLayout.h"
#include "../../platform/Dialogs.h"
#include "../Context.h"

namespace bc::uiControls {

// Snapshot of the front StarCraft native dialog with its visible controls in
// spoken reading order. Uses portable MenuLayout::Rect instead of Win32 RECT.
struct MenuView {
  uint32_t address = 0;
  std::string name;
  Screen screen = Screen::Unknown;
  MenuLayout::Rect bounds{};
  std::vector<DialogControl> items;

  bool same(const MenuView& o) const { return address == o.address && name == o.name && screen == o.screen; }

  const DialogControl* find(int index) const {
    for (const auto& c : items)
      if (c.index == index) return &c;
    return nullptr;
  }

  // Labels can share a control ID, so focus identity uses the native address.
  const DialogControl* at(uint32_t control) const {
    for (const auto& c : items)
      if (c.address == control) return &c;
    return nullptr;
  }

  static bool usable(const DialogControl& c) { return !c.isText(); }
};

// Joins multi-line StarCraft text into one spoken string, pausing at sentence
// or heading breaks while keeping wrapped lines flowing naturally.
inline std::string flowText(const std::string& text) {
  std::string out;
  size_t from = 0;
  while (from <= text.size()) {
    const size_t end = std::min(text.find('\n', from), text.size());
    const bool indented = from < text.size() && text[from] == ' ';
    const std::string line = trim(text.substr(from, end - from));
    from = end + 1;
    if (line.empty()) continue;
    if (!out.empty()) {
      const bool ended = std::ispunct(static_cast<unsigned char>(out.back())) != 0;
      const bool wraps = indented || std::islower(static_cast<unsigned char>(line.front())) != 0;
      out += ended || wraps ? " " : ". ";
    }
    out += line;
  }
  return out;
}

// Formats the currently chosen entry and 1-based position of a List or Combo.
inline std::string formatEntryValue(const Context& ctx, const DialogControl& c) {
  if (c.entries.empty()) return ctx.t("SCREEN_LIST_EMPTY");
  const int selected = c.isCombo() ? c.current : c.selected;
  if (selected < 0 || static_cast<size_t>(selected) >= c.entries.size()) return ctx.t("SCREEN_LIST_NONE");
  return flowText(c.entries[static_cast<size_t>(selected)]) + ", " +
         ctx.t("MENU_POSITION", {arg(selected + 1), arg(c.entries.size())});
}

}  // namespace bc::uiControls
