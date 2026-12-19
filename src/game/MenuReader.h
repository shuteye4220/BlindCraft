// BlindCraft - StarCraft's own screens, read aloud and worked from the keyboard.
// SPDX-License-Identifier: MIT
//
// At StarCraft's menus (main menu, campaigns, mission briefings, score
// screens) and for the boxes it opens over a match (tips, its own game menu),
// BlindCraft reads the front dialog from StarCraft's memory, speaks it, and
// lets the player move through it:
//   Up/Down          every line and button
//   Tab/Shift+Tab    only what can be used
//   Enter or Space   works the button, with an ordinary mouse click
//   F1 help, F2 the whole screen again
// Every other key goes to StarCraft, so its own hotkeys and Escape work. In a
// list or a text box StarCraft has the arrows and Enter too; BlindCraft then
// says what the list is on.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "../platform/Dialogs.h"
#include "Context.h"

namespace bc {

class MenuReader {
 public:
  static constexpr int kCampaigns = 6;

  explicit MenuReader(Context& ctx) : ctx_(ctx) {}

  // Once per frame at StarCraft's menus. `automatic`: BWAPI is clicking
  // through them to start a game, so only a screen that stays is read.
  void menuFrame(bool automatic);
  // Once per frame during a match.
  void gameFrame();
  // Nothing to read now (BlindCraft's own menu is open, say).
  void rest();
  // True while a screen is being read and wants the keys.
  bool reading() const { return !shown_.items.empty(); }
  void key(const KeyEvent& k);

  // Goes from the main menu to a campaign, 1 (Rebel Yell) to 6 (The Queen of
  // Blades), stopping only for what the player has to decide.
  void startCampaign(int number);

 private:
  struct View {
    uint32_t address = 0;
    std::string name;
    Screen screen = Screen::Unknown;
    RECT rect{};
    std::vector<DialogControl> items;  // in the order they are read

    bool same(const View& o) const { return address == o.address && name == o.name && screen == o.screen; }
    const DialogControl* find(int index) const {
      for (const auto& c : items)
        if (c.index == index) return &c;
      return nullptr;
    }
    // Labels can share a number, so for "the same control as before":
    const DialogControl* at(uint32_t control) const {
      for (const auto& c : items)
        if (c.address == control) return &c;
      return nullptr;
    }
  };

  View look(bool inMatch) const;
  void joinScores(View& v) const;
  void frame(bool inMatch, uint64_t settleMs);
  void show(View v);
  void update(View v);
  bool travel(const View& v);

  std::string label(const View& v, const DialogControl& c) const;
  std::string describe(size_t item) const;
  std::string texts(const View& v) const;
  static bool quiet(const View& v, const DialogControl& c);
  static bool usable(const DialogControl& c) { return !c.isText(); }
  size_t firstItem(const View& v) const;
  bool onlyText() const;

  void speakScreen(bool interrupt);
  void speakItem(bool interrupt = true);
  void move(int dir, bool usableOnly);
  void activate();
  void press(const DialogControl& c);
  void click(int x, int y);
  void work();  // carries out the click, a step at a time
  StarCraftKeys wantedKeys() const;

  Context& ctx_;
  View shown_;      // what the player was last told about
  size_t item_ = 0;
  View pending_;    // what was last seen, until it has stood still
  uint64_t movingSinceMs_ = 0, changedMs_ = 0;
  uint64_t lastLookMs_ = 0;
  bool acted_ = false;      // a key was pressed since the last announcement
  bool explained_ = false;  // the keys were explained once

  struct Click {
    int x = 0, y = 0;
    int step = 0;  // 0: none
    uint64_t atMs = 0;
  } click_;

  int campaign_ = 0;  // being travelled to
  int travelStep_ = 0;
  uint64_t travelPressMs_ = 0;
  uint64_t campaignPressMs_ = 0;  // a campaign was chosen; nothing happened yet
};

} // namespace bc
