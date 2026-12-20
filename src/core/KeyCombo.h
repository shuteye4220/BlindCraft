// BlindCraft - a key with its modifiers, and its readable name.
// SPDX-License-Identifier: MIT
#pragma once

#include <cstdint>
#include <string>

namespace bc {

struct KeyCombo {
  uint16_t vk = 0;  // Windows virtual-key code
  bool ctrl = false, shift = false, alt = false;

  uint32_t code() const { return vk | (ctrl ? 0x10000u : 0) | (shift ? 0x20000u : 0) | (alt ? 0x40000u : 0); }
  static KeyCombo fromCode(uint32_t c) {
    KeyCombo k;
    k.vk = static_cast<uint16_t>(c & 0xFFFF);
    k.ctrl = (c & 0x10000u) != 0;
    k.shift = (c & 0x20000u) != 0;
    k.alt = (c & 0x40000u) != 0;
    return k;
  }
  bool operator==(const KeyCombo& o) const { return code() == o.code(); }
  bool operator<(const KeyCombo& o) const { return code() < o.code(); }

  // "Ctrl+Shift+E", "Page Down", "Semicolon". Empty for an unknown key.
  std::string name() const;
  // The reverse of name(); false for anything it can't read.
  static bool parse(const std::string& text, KeyCombo& out);
};

// The name of a key without modifiers, or "" when BlindCraft has none for it.
std::string keyName(uint16_t vk);

} // namespace bc
