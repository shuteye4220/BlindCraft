// SPDX-License-Identifier: MIT
#include "KeyCombo.h"

#include <cctype>
#include <cstring>

namespace bc {

namespace {

struct Named {
  uint16_t vk;
  const char* name;
};

// Windows virtual-key codes (winuser.h), so this builds without Windows.
const Named kNames[] = {
    {0x08, "Backspace"}, {0x09, "Tab"}, {0x0D, "Enter"}, {0x13, "Pause"}, {0x1B, "Escape"},
    {0x20, "Space"}, {0x21, "Page Up"}, {0x22, "Page Down"}, {0x23, "End"}, {0x24, "Home"},
    {0x25, "Left"}, {0x26, "Up"}, {0x27, "Right"}, {0x28, "Down"}, {0x2D, "Insert"}, {0x2E, "Delete"},
    {0x60, "Keypad 0"}, {0x61, "Keypad 1"}, {0x62, "Keypad 2"}, {0x63, "Keypad 3"}, {0x64, "Keypad 4"},
    {0x65, "Keypad 5"}, {0x66, "Keypad 6"}, {0x67, "Keypad 7"}, {0x68, "Keypad 8"}, {0x69, "Keypad 9"},
    {0x6A, "Keypad Star"}, {0x6B, "Keypad Plus"}, {0x6D, "Keypad Minus"}, {0x6E, "Keypad Dot"},
    {0x6F, "Keypad Slash"},
    {0xBA, "Semicolon"}, {0xBB, "Equals"}, {0xBC, "Comma"}, {0xBD, "Minus"}, {0xBE, "Period"},
    {0xBF, "Slash"}, {0xC0, "Backquote"}, {0xDB, "Left Bracket"}, {0xDC, "Backslash"},
    {0xDD, "Right Bracket"}, {0xDE, "Apostrophe"},
};

bool same(const std::string& a, const char* b) {
  if (a.size() != std::strlen(b)) return false;
  for (size_t i = 0; i < a.size(); ++i)
    if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
  return true;
}

}  // namespace

std::string keyName(uint16_t vk) {
  if ((vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z')) return std::string(1, static_cast<char>(vk));
  if (vk >= 0x70 && vk <= 0x7B) return "F" + std::to_string(vk - 0x70 + 1);
  for (const auto& n : kNames)
    if (n.vk == vk) return n.name;
  return {};
}

std::string KeyCombo::name() const {
  const std::string key = keyName(vk);
  if (key.empty()) return {};
  std::string s;
  if (ctrl) s += "Ctrl+";
  if (alt) s += "Alt+";
  if (shift) s += "Shift+";
  return s + key;
}

bool KeyCombo::parse(const std::string& text, KeyCombo& out) {
  KeyCombo k;
  std::string rest = text;
  // Modifiers, in any order, each followed by '+'.
  for (;;) {
    const size_t plus = rest.find('+');
    if (plus == std::string::npos || plus == 0 || plus + 1 >= rest.size()) break;
    const std::string mod = rest.substr(0, plus);
    if (same(mod, "Ctrl") || same(mod, "Control")) k.ctrl = true;
    else if (same(mod, "Shift")) k.shift = true;
    else if (same(mod, "Alt")) k.alt = true;
    else break;
    rest = rest.substr(plus + 1);
  }
  if (rest.size() == 1 && std::isalnum(static_cast<unsigned char>(rest[0]))) {
    k.vk = static_cast<uint16_t>(std::toupper(static_cast<unsigned char>(rest[0])));
    out = k;
    return true;
  }
  if ((rest[0] == 'F' || rest[0] == 'f') && rest.size() <= 3 && rest.size() >= 2) {
    int n = 0;
    for (size_t i = 1; i < rest.size(); ++i) {
      if (!std::isdigit(static_cast<unsigned char>(rest[i]))) return false;
      n = n * 10 + (rest[i] - '0');
    }
    if (n < 1 || n > 12) return false;
    k.vk = static_cast<uint16_t>(0x70 + n - 1);
    out = k;
    return true;
  }
  for (const auto& n : kNames)
    if (same(rest, n.name)) {
      k.vk = n.vk;
      out = k;
      return true;
    }
  return false;
}

} // namespace bc
