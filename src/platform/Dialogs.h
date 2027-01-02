// BlindCraft - StarCraft's own screens, read from its memory.
// SPDX-License-Identifier: MIT
//
// StarCraft draws its menus itself, so Windows and screen readers see an
// empty window. Every screen is a list of "dialogs" with controls in them
// (buttons, lists, text). BWAPI documents their layout for 1.16.1
// (bwapi/BWAPI/Source/BW/Dialog.h and Offsets.h); this file reads the same
// structures from outside. It only reads: controls are worked with ordinary
// mouse messages (platform/NativeInput.cpp).
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "../core/MenuLayout.h"
#include "Win.h"

namespace bc {

struct DialogControl {
  enum class Type : uint16_t {
    Dialog, DefaultButton, Button, Option, CheckBox, Image, HScroll, VScroll, Edit, TextLeft, TextRight,
    TextCentre, List, Combo, HighlightButton
  };
  uint32_t address = 0;
  Type type = Type::Image;
  int index = 0;       // the number StarCraft knows the control by
  uint32_t flags = 0;
  RECT rect{};         // on StarCraft's 640x480 screen
  RECT hot{};          // where a click works it; buttons are often smaller than their rect
  std::string text;    // cleaned: no colour codes, no hotkey letter in front
  bool checked = false;
  std::vector<std::string> entries;  // List and Combo
  bool entriesReadable = true;       // distinguish a failed read from an empty list
  int selected = -1;
  int current = -1;  // committed entry; selected may be a temporary mouse highlight
  uint8_t direction = 0;  // bDirection bit 0: combo expands upwards
  int firstShown = 0, rowHeight = 0, rowsShown = 0;  // what is scrolled into view

  // Converts the inclusive bounds read from StarCraft to MenuLayout's
  // half-open bounds, so the last row doesn't lose its bottom pixel.
  MenuLayout::Rect layoutRect() const;
  // Converts the inclusive response/hotspot rect (`hot`) to half-open logical
  // coordinates for MenuLayout::rectCenter().
  MenuLayout::Rect hotLayoutRect() const;
  bool visible() const { return (flags & 0x8) != 0; }
  bool disabled() const { return (flags & 0x2) != 0; }
  // Classic sets/clears this bit on the edit control when activating its
  // text input; the parent's active child is not the same signal.
  bool editActive() const { return type == Type::Edit && (flags & 0x40000000) != 0; }
  bool isButton() const {
    return type == Type::DefaultButton || type == Type::Button || type == Type::HighlightButton;
  }
  bool isOption() const { return type == Type::Option || type == Type::CheckBox; }
  bool isListBox() const { return type == Type::List; }
  bool isCombo() const { return type == Type::Combo; }
  bool comboOpen() const { return isCombo() && (flags & 0x00100000) != 0; }  // BWAPI CTRL_TOP
  // Both controls have the same entry layout even when their behavior differs.
  bool hasEntries() const { return isListBox() || isCombo(); }
  bool isText() const { return type == Type::TextLeft || type == Type::TextRight || type == Type::TextCentre; }
};

struct GameDialog {
  uint32_t address = 0;
  std::string name;  // StarCraft's internal name, e.g. "MainMenu"
  uint32_t flags = 0;
  RECT rect{};
  std::vector<DialogControl> controls;

  // Converts the dialog's inclusive native bounds to half-open logical coords.
  MenuLayout::Rect layoutRect() const;
  bool visible() const { return (flags & 0x8) != 0; }
  const DialogControl* find(int index) const {
    for (const auto& c : controls)
      if (c.index == index) return &c;
    return nullptr;
  }
};

class StarCraftMemory {
 public:
  StarCraftMemory() = default;
  ~StarCraftMemory() { close(); }
  StarCraftMemory(const StarCraftMemory&) = delete;
  StarCraftMemory& operator=(const StarCraftMemory&) = delete;

  // StarCraft locks other programs out of its process once it runs, so the
  // handle has to be the one BlindCraft got when it started StarCraft. For a
  // StarCraft started elsewhere, opening it is tried and may be refused.
  // Cheap when already attached. The handle passed in stays the caller's.
  bool attach(HWND window, HANDLE started);
  void close();
  bool attached() const { return process_ != nullptr; }

  GameMode mode() const;
  Screen screen() const;
  // StarCraft's dialogs, front one first. With `want`, only those it says
  // yes to (it sees the dialog without its controls).
  std::vector<GameDialog> dialogs(const std::function<bool(const GameDialog&)>& want = {}) const;

  // During a match. What the mission is about now; empty if it doesn't say.
  std::string objectives() const;
  // The lines of text over the map (mission hints, "new objectives", chat),
  // as they stand on the screen now; `next` is the line StarCraft writes next.
  static constexpr int kScreenLines = 11;
  bool screenLines(std::vector<std::string>& lines, int& next) const;
  // Returns true if StarCraft 1.16.1's in-game chat input box is currently
  // open (Send Message Type at 0x0068C144 != 0), false if closed, or
  // std::nullopt if StarCraft memory cannot be read.
  std::optional<bool> chatOpen() const;

  bool read(uint32_t address, void* out, size_t size) const;
  std::string readText(uint32_t address, size_t limit) const;

 private:
  bool readControl(uint32_t address, const RECT& parent, DialogControl& out, uint32_t& next) const;
  HANDLE process_ = nullptr;
  DWORD pid_ = 0;
};

// StarCraft text to UTF-8: colour codes dropped, line breaks kept.
std::string cleanGameText(const std::string& raw);

} // namespace bc
