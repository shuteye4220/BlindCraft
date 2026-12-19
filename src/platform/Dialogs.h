// BlindCraft - StarCraft's own screens, read from its memory.
// SPDX-License-Identifier: MIT
//
// StarCraft draws its menus itself, so Windows and screen readers see an
// empty window. Every screen is a list of "dialogs" with controls in them
// (buttons, lists, text). BWAPI documents their layout for 1.16.1
// (bwapi/BWAPI/Source/BW/Dialog.h and Offsets.h); this file reads the same
// structures from outside. It only reads: controls are worked with ordinary
// mouse messages (game/MenuReader.cpp).
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "Win.h"

namespace bc {

// gwGameMode: what the program as a whole is doing.
enum class GameMode : int { Intro = 0, Run = 3, Menus = 4, Cinematic = 10, Unknown = -1 };

// glGluesMode: which menu screen is up.
enum class Screen : int {
  MainMenu = 0, Connect = 2, Lobby = 3, BattleNet = 4, Login = 5, Campaign = 6,
  BriefingTerran = 7, BriefingZerg = 8, BriefingProtoss = 9, GameList = 10, Create = 11, CreateMulti = 12,
  Load = 13, ScoreFirst = 14, ScoreLast = 19, ExpansionCampaign = 22, Unknown = -1
};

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
  int selected = -1;
  int firstShown = 0, rowHeight = 0, rowsShown = 0;  // List: what is scrolled into view

  bool visible() const { return (flags & 0x8) != 0; }
  bool disabled() const { return (flags & 0x2) != 0; }
  bool isButton() const {
    return type == Type::DefaultButton || type == Type::Button || type == Type::HighlightButton;
  }
  bool isOption() const { return type == Type::Option || type == Type::CheckBox; }
  bool isList() const { return type == Type::List || type == Type::Combo; }
  bool isText() const { return type == Type::TextLeft || type == Type::TextRight || type == Type::TextCentre; }
};

struct GameDialog {
  uint32_t address = 0;
  std::string name;  // StarCraft's internal name, e.g. "MainMenu"
  uint32_t flags = 0;
  RECT rect{};
  std::vector<DialogControl> controls;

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
