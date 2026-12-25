// SPDX-License-Identifier: MIT
#include "Menu.h"

#include <algorithm>

#include <cctype>

#include "../platform/Win.h"
#include "Context.h"

namespace bc {

void MenuStack::push(Menu m) {
  // Keep a starting position the caller chose (e.g. the current value),
  // as long as no page before it was dropped.
  const size_t page = m.page, item = m.item;
  const bool keep = page < m.pages.size() &&
                    std::none_of(m.pages.begin(), m.pages.begin() + static_cast<long>(page + 1),
                                 [](const MenuPage& p) { return p.items.empty(); }) &&
                    item < m.pages[page].items.size();
  m.dropEmptyPages();
  if (keep) {
    m.page = page;
    m.item = item;
  }
  if (m.empty()) {
    ctx_.audio.error();
    ctx_.say("MENU_NOTHING");
    return;
  }
  if (stack_.size() >= 8) stack_.erase(stack_.begin());  // never let menus pile up
  stack_.push_back(std::move(m));
  ctx_.audio.modeChange();
  speak(true);
}

void MenuStack::reset(Menu m) {
  stack_.clear();
  push(std::move(m));
}

void MenuStack::pop() {
  if (!stack_.empty()) stack_.pop_back();
}

void MenuStack::speak(bool withTitle) {
  if (stack_.empty()) return;
  const Menu& m = stack_.back();
  const MenuPage& page = m.pages[m.page];
  std::string text;
  if (withTitle) {
    text = m.title;
    if (m.pages.size() > 1)
      text += ", " + ctx_.t("MENU_PAGE", {page.title, arg(static_cast<int>(m.page + 1)),
                                         arg(static_cast<int>(m.pages.size()))});
    text += ". ";
  }
  if (const MenuItem* it = m.current()) {
    text += it->label;
    text += ", " + ctx_.t("MENU_POSITION", {arg(static_cast<int>(m.item + 1)),
                                           arg(static_cast<int>(page.items.size()))});
  }
  ctx_.sayText(text);
}

void MenuStack::key(const KeyEvent& k) {
  if (stack_.empty()) return;
  Menu& m = stack_.back();
  auto& items = m.pages[m.page].items;
  switch (k.vk) {
    case VK_ESCAPE:
      stack_.pop_back();
      ctx_.audio.deselect();
      if (!stack_.empty()) speak(true);
      else if (onCloseLast) onCloseLast();
      else ctx_.say("MENU_CLOSED");
      return;
    case VK_UP: case VK_DOWN: {
      if (items.empty()) return;
      const size_t before = m.item;
      m.item = (m.item + (k.vk == VK_DOWN ? 1 : items.size() - 1)) % items.size();
      if ((k.vk == VK_DOWN && m.item < before) || (k.vk == VK_UP && m.item > before))
        ctx_.audio.menuWrap();
      else
        ctx_.audio.menuMove();
      speak(false);
      return;
    }
    case VK_HOME: m.item = 0; ctx_.audio.menuMove(); speak(false); return;
    case VK_END: m.item = items.empty() ? 0 : items.size() - 1; ctx_.audio.menuMove(); speak(false); return;
    case VK_LEFT: case VK_RIGHT:
      if (m.pages.size() < 2) { ctx_.audio.menuWrap(); return; }
      m.page = (m.page + (k.vk == VK_RIGHT ? 1 : m.pages.size() - 1)) % m.pages.size();
      m.item = 0;
      ctx_.audio.menuMove();
      speak(true);
      return;
    case VK_RETURN: case VK_SPACE: {
      const MenuItem* it = m.current();
      if (!it || !it->run) {
        ctx_.audio.error();
        return;
      }
      auto run = it->run;  // copy: running it may close or replace menus
      ctx_.note("menu", (m.title.empty() ? std::string() : m.title + " > ") + it->label);
      if (!it->keepOpen) stack_.pop_back();
      run();
      return;
    }
    case VK_F1: ctx_.say("HELP_MENU"); return;
    default: break;
  }
  // First-letter navigation.
  if (k.vk >= 'A' && k.vk <= 'Z' && !items.empty() && !k.ctrl) {
    const char want = static_cast<char>(k.vk);
    for (size_t n = 1; n <= items.size(); ++n) {
      const size_t i = (m.item + n) % items.size();
      const std::string& label = items[i].label;
      if (!label.empty() && std::toupper(static_cast<unsigned char>(label[0])) == want) {
        m.item = i;
        ctx_.audio.menuMove();
        speak(false);
        return;
      }
    }
    ctx_.audio.menuWrap();
  }
}

} // namespace bc
