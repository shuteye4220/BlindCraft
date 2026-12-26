// BlindCraft - list menus (actions, build, production, research).
// SPDX-License-Identifier: MIT
//
// A menu has pages (Left/Right) of items (Up/Down). Enter or Space runs an
// item; items marked keepOpen leave the menu open so, for example, Enter can
// be pressed five times to queue five Marines. Typing a letter jumps to the
// next item starting with it.
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "../core/KeyMap.h"

namespace bc {

struct Context;
struct KeyEvent;

struct MenuItem {
  std::string label;
  std::function<void()> run;  // empty for an informational line
  bool keepOpen = false;
  // Language-independent metadata used by quick-command shortcut layers.
  // Defaults preserve aggregate initialization for regular UI menus.
  std::string orderId;
  QuickLayer layer = QuickLayer::None;
  bool immediate = false;  // true: run at once instead of waiting for Enter
};

struct MenuPage {
  std::string title;
  std::vector<MenuItem> items;
};

struct Menu {
  std::string title;
  std::vector<MenuPage> pages;
  size_t page = 0;
  size_t item = 0;

  bool empty() const {
    for (const auto& p : pages)
      if (!p.items.empty()) return false;
    return true;
  }
  void dropEmptyPages() {
    std::vector<MenuPage> keep;
    for (auto& p : pages)
      if (!p.items.empty()) keep.push_back(std::move(p));
    pages = std::move(keep);
    page = 0;
    item = 0;
  }
  const MenuItem* current() const {
    if (page >= pages.size() || item >= pages[page].items.size()) return nullptr;
    return &pages[page].items[item];
  }
};

// The stack of open menus plus their keyboard handling, shared by in-game
// menus and the game setup screens.
class MenuStack {
 public:
  explicit MenuStack(Context& ctx) : ctx_(ctx) {}
  bool isOpen() const { return !stack_.empty(); }
  // Opens a menu on top. Empty pages are dropped; an empty menu says so.
  void push(Menu m);
  // Like push() but without the sound and the spoken title.
  void pushQuiet(Menu m) { stack_.push_back(std::move(m)); }
  // Replaces the whole stack with one menu.
  void reset(Menu m);
  void pop();
  void clear() { stack_.clear(); }
  // Handles a key for the top menu. Escape on the last menu closes it and
  // calls onCloseLast (if set) instead of speaking "menu closed".
  void key(const KeyEvent& k);
  void speak(bool withTitle);
  std::function<void()> onCloseLast;

 private:
  Context& ctx_;
  std::vector<Menu> stack_;
};

} // namespace bc
