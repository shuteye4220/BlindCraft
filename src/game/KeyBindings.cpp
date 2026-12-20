// SPDX-License-Identifier: MIT
//
// Custom keys for the Sound RTS controls. The handler keeps its default
// keys; a remap table turns the key you press into the default key of the
// action you gave it. Assigning a key swaps: whatever the new key did moves
// to the action's old key, so no action is ever lost. Saved as readable
// text in blindcraft.ini ("rts_keys = Ctrl+Q=Q;Q=Ctrl+Q").
#include "../core/KeyCombo.h"
#include "../platform/Win.h"
#include "Session.h"

namespace bc {

namespace {

uint32_t combo(const char* text) {
  KeyCombo k;
  KeyCombo::parse(text, k);
  return k.code();
}

// Keys that must stay where they are: the game menu (the way back into
// this menu), keys to StarCraft, chat, and Escape (cancels a new key).
bool reserved(const KeyCombo& k) {
  return k.vk == VK_F10 || k.vk == VK_F11 || k.vk == VK_F7 || k.vk == VK_ESCAPE || k.vk == VK_SNAPSHOT ||
         (k.vk == VK_F1 && k.ctrl && k.shift);
}

}  // namespace

std::vector<Session::Binding> Session::rtsBindings() const {
  std::vector<Binding> b;
  auto add = [&](int group, const std::string& label, const char* key) { b.push_back({group, label, combo(key)}); };
  auto t = [this](const char* key, std::initializer_list<std::string> args = {}) { return ctx_.t(key, args); };
  // 0: map
  add(0, t("KB_SQUARE", {t("DIR_N")}), "Up");
  add(0, t("KB_SQUARE", {t("DIR_S")}), "Down");
  add(0, t("KB_SQUARE", {t("DIR_W")}), "Left");
  add(0, t("KB_SQUARE", {t("DIR_E")}), "Right");
  add(0, t("KB_SQUARE5", {t("DIR_N")}), "Shift+Up");
  add(0, t("KB_SQUARE5", {t("DIR_S")}), "Shift+Down");
  add(0, t("KB_SQUARE5", {t("DIR_W")}), "Shift+Left");
  add(0, t("KB_SQUARE5", {t("DIR_E")}), "Shift+Right");
  add(0, t("KB_YOUR_SQUARES_NEXT"), "Page Down");
  add(0, t("KB_YOUR_SQUARES_PREV"), "Page Up");
  add(0, t("KB_ENEMY_SQUARES_NEXT"), "Ctrl+Page Down");
  add(0, t("KB_ENEMY_SQUARES_PREV"), "Ctrl+Page Up");
  add(0, t("KB_RES_SQUARES_NEXT"), "Shift+Page Down");
  add(0, t("KB_RES_SQUARES_PREV"), "Shift+Page Up");
  add(0, t("KB_UNEXPLORED_NEXT"), "Alt+Page Down");
  add(0, t("KB_UNEXPLORED_PREV"), "Alt+Page Up");
  add(0, t("KB_ZOOM"), "F8");
  add(0, t("KB_BASE"), "Ctrl+Home");
  add(0, t("KB_ALERT"), "Backquote");
  for (int i = 0; i < 4; ++i) {
    const std::string n = std::to_string(i + 2);
    add(0, t("KB_MARKER_GO", {n}), (n).c_str());
    add(0, t("KB_MARKER_SET", {n}), ("Ctrl+" + n).c_str());
  }
  // 1: targets
  add(1, t("KB_TARGET_NEXT"), "Tab");
  add(1, t("KB_TARGET_PREV"), "Shift+Tab");
  add(1, t("KB_TARGET_USEFUL"), "Ctrl+Tab");
  add(1, t("KB_EXAMINE"), "Slash");
  // 2: choosing units
  add(2, t("KB_Q"), "Q");
  add(2, t("KB_Q_BACK"), "Shift+Q");
  add(2, t("KB_Q_MAP"), "Ctrl+Q");
  add(2, t("KB_W"), "W");
  add(2, t("KB_W_IDLE"), "Alt+W");
  add(2, t("KB_W_ALL"), "Ctrl+W");
  add(2, t("KB_E"), "E");
  add(2, t("KB_E_BACK"), "Shift+E");
  add(2, t("KB_E_IDLE"), "Alt+E");
  add(2, t("KB_E_IDLE2"), "Apostrophe");
  add(2, t("KB_E_ALL"), "Ctrl+E");
  add(2, t("KB_E_REPORT"), "Ctrl+Shift+E");
  add(2, t("KB_D"), "D");
  add(2, t("KB_D_IDLE"), "Alt+D");
  add(2, t("KB_S"), "S");
  add(2, t("KB_S_ALL"), "Ctrl+S");
  add(2, t("KB_S_BOTH"), "Shift+S");
  add(2, t("KB_SAME_TYPE"), "1");
  add(2, t("KB_SAME_TYPE_MAP"), "Ctrl+1");
  add(2, t("KB_NOBODY"), "0");
  static const char* one[] = {"R", "T", "Y", "U", "I", "O", "P"};
  static const char* all[] = {"F", "G", "H", "J", "K", "L", "Semicolon"};
  for (int i = 0; i < 7; ++i) {
    const std::string kind = t(("SLOT_" + std::to_string(i)).c_str());
    add(2, t("KB_KIND_ONE", {kind}), one[i]);
    add(2, t("KB_KIND_ONE_BACK", {kind}), ("Shift+" + std::string(one[i])).c_str());
    add(2, t("KB_KIND_ALL_MAP", {kind}), ("Ctrl+" + std::string(one[i])).c_str());
    add(2, t("KB_KIND_TYPE_MAP", {kind}), ("Ctrl+Shift+" + std::string(one[i])).c_str());
    add(2, t("KB_KIND_ALL_HERE", {kind}), all[i]);
    add(2, t("KB_KIND_TYPE_HERE", {kind}), ("Shift+" + std::string(all[i])).c_str());
  }
  for (int g = 6; g <= 9; ++g) {
    const std::string n = std::to_string(g);
    add(2, t("KB_GROUP_RECALL", {n}), n.c_str());
    add(2, t("KB_GROUP_SET", {n}), ("Ctrl+" + n).c_str());
    add(2, t("KB_GROUP_ADD", {n}), ("Shift+" + n).c_str());
  }
  // 3: orders
  add(3, t("KB_ORDER_NEXT"), "A");
  add(3, t("KB_ORDER_PREV"), "Shift+A");
  add(3, t("KB_ORDER_GO"), "Enter");
  add(3, t("KB_ORDER_QUEUE"), "Shift+Enter");
  add(3, t("KB_DEFAULT_ORDER"), "Backspace");
  add(3, t("KB_DEFAULT_QUEUE"), "Shift+Backspace");
  add(3, t("KB_REPEAT_ORDER"), "Alt+G");
  add(3, t("KB_RECHOOSE_ORDER"), "Alt+R");
  add(3, t("KB_BUILD_FIND"), "B");
  add(3, t("KB_BUILD_FIND_HOME"), "Shift+B");
  add(3, t("KB_BUILD_HERE"), "N");
  add(3, t("KB_BUILD_LAYER"), "Ctrl+N");
  add(3, t("KB_RALLY_SET"), "M");
  add(3, t("KB_RALLY_GO"), "Shift+M");
  add(3, t("KB_RALLY_CLEAR"), "Ctrl+Shift+M");
  // 4: information
  add(4, t("KB_MINERALS"), "Z");
  add(4, t("KB_GAS"), "X");
  add(4, t("KB_SUPPLY"), "C");
  add(4, t("KB_HEALTH"), "V");
  add(4, t("KB_STATUS_FOLLOW"), "Space");
  add(4, t("KB_HELP"), "F1");
  add(4, t("KB_REPEAT"), "F2");
  add(4, t("KB_PREVIOUS"), "F5");
  add(4, t("KB_TIME"), "F3");
  add(4, t("KB_PRODUCTION"), "F4");
  add(4, t("KB_MAP_INFO"), "F9");
  add(4, t("KB_ENEMIES"), "Shift+F9");
  // 5: settings
  add(5, t("KB_VOLUME_UP"), "Home");
  add(5, t("KB_VOLUME_DOWN"), "End");
  add(5, t("KB_FASTER"), "Ctrl+Equals");
  add(5, t("KB_SLOWER"), "Ctrl+Minus");
  add(5, t("KB_PAUSE"), "Pause");
  add(5, t("KB_SPEECH"), "F12");
  add(5, t("KB_LANGUAGE"), "Ctrl+F12");
  add(5, t("KB_SOUNDS"), "Ctrl+M");
  return b;
}

void Session::loadKeyRemap() {
  remap_.clear();
  const std::string text = ctx_.config.getString("rts_keys", "");
  size_t pos = 0;
  while (pos < text.size() && remap_.size() < 400) {
    size_t end = text.find(';', pos);
    if (end == std::string::npos) end = text.size();
    const std::string pair = text.substr(pos, end - pos);
    pos = end + 1;
    // "Ctrl+Q=Q": the last '=' splits (the Equals key is spelled out).
    const size_t eq = pair.rfind('=');
    if (eq == std::string::npos) continue;
    KeyCombo from, to;
    if (KeyCombo::parse(pair.substr(0, eq), from) && KeyCombo::parse(pair.substr(eq + 1), to) && !(from == to) &&
        !reserved(from) && !reserved(to))
      remap_[from.code()] = to.code();
  }
}

void Session::saveKeyRemap() {
  std::string text;
  for (const auto& r : remap_) {
    if (!text.empty()) text += ';';
    text += KeyCombo::fromCode(r.first).name() + "=" + KeyCombo::fromCode(r.second).name();
  }
  ctx_.config.set("rts_keys", text);
  ctx_.saveConfig();
}

uint32_t Session::physicalFor(uint32_t logical) const {
  for (const auto& r : remap_)
    if (r.second == logical) return r.first;
  // Not remapped away? Then its own key, unless that key now does something else.
  return remap_.count(logical) ? 0 : logical;
}

void Session::applyRemap(KeyEvent& k) const {
  KeyCombo c;
  c.vk = k.vk;
  c.ctrl = k.ctrl;
  c.shift = k.shift;
  c.alt = k.alt;
  auto it = remap_.find(c.code());
  if (it == remap_.end()) return;
  const KeyCombo to = KeyCombo::fromCode(it->second);
  k.vk = to.vk;
  k.ctrl = to.ctrl;
  k.shift = to.shift;
  k.alt = to.alt;
}

void Session::openKeyBindings(size_t pageAt, size_t itemAt) {
  static const char* pages[] = {"KB_PAGE_MAP", "KB_PAGE_TARGETS", "KB_PAGE_UNITS", "KB_PAGE_ORDERS", "KB_PAGE_INFO",
                                "KB_PAGE_SETTINGS"};
  Menu m;
  m.title = ctx_.t("KEY_BINDINGS");
  const auto all = rtsBindings();
  for (int g = 0; g < 6; ++g) {
    MenuPage page{ctx_.t(pages[g]), {}};
    for (const Binding& b : all) {
      if (b.group != g) continue;
      const uint32_t phys = physicalFor(b.def);
      std::string label = b.label + ": " + (phys ? KeyCombo::fromCode(phys).name() : ctx_.t("KB_NO_KEY"));
      if (phys != b.def) label += ", " + ctx_.t("KB_CHANGED", {KeyCombo::fromCode(b.def).name()});
      const size_t p = static_cast<size_t>(g), i = page.items.size();
      page.items.push_back({label, [this, b, p, i] {
        capturing_ = true;
        captureFor_ = b.def;
        captureLabel_ = b.label;
        capturePage_ = p;
        captureItem_ = i;
        ctx_.say("KB_PRESS_NEW", {b.label});
      }});
    }
    m.pages.push_back(std::move(page));
  }
  MenuPage reset{ctx_.t("KB_PAGE_RESET"), {}};
  reset.items.push_back({ctx_.t("KB_RESET_ALL", {arg(static_cast<int>(remap_.size()))}), [this] {
    remap_.clear();
    saveKeyRemap();
    ctx_.say("KB_RESET_DONE");
    openKeyBindings(6, 0);
  }});
  reset.items.push_back({ctx_.t("KB_NOTE"), nullptr});
  m.pages.push_back(std::move(reset));
  m.page = std::min(pageAt, m.pages.size() - 1);
  m.item = std::min(itemAt, m.pages[m.page].items.size() - 1);
  menus_.clear();
  if (pageAt == 0 && itemAt == 0) openMenu(std::move(m));
  else menus_.pushQuiet(std::move(m));
}

// The key after choosing an action: becomes that action's key.
bool Session::captureKey(const KeyEvent& k) {
  if (!capturing_) return false;
  if (k.repeat) return true;
  KeyCombo pressed;
  pressed.vk = k.vk;
  pressed.ctrl = k.ctrl;
  pressed.shift = k.shift;
  pressed.alt = k.alt;
  if (k.vk == VK_ESCAPE) {
    capturing_ = false;
    ctx_.say("KB_CANCELLED");
    openKeyBindings(capturePage_, captureItem_);
    return true;
  }
  if (reserved(pressed) || pressed.name().empty()) {
    ctx_.audio.error();
    ctx_.say("KB_RESERVED", {pressed.name().empty() ? ctx_.t("KB_THAT_KEY") : pressed.name()});
    return true;  // still waiting
  }
  capturing_ = false;
  const uint32_t newKey = pressed.code();
  const uint32_t oldKey = physicalFor(captureFor_);
  if (newKey == oldKey) {
    ctx_.say("KB_UNCHANGED", {captureLabel_, pressed.name()});
    openKeyBindings(capturePage_, captureItem_);
    return true;
  }
  // What the new key did until now, and who has it.
  const uint32_t displaced = remap_.count(newKey) ? remap_[newKey] : newKey;
  remap_[newKey] = captureFor_;
  if (oldKey) remap_[oldKey] = displaced;
  // Drop entries that are the default anyway.
  for (auto it = remap_.begin(); it != remap_.end();)
    it = it->first == it->second ? remap_.erase(it) : std::next(it);
  saveKeyRemap();
  std::string movedTo;
  for (const Binding& b : rtsBindings())
    if (b.def == displaced && displaced != captureFor_) movedTo = b.label;
  if (!movedTo.empty() && oldKey)
    ctx_.say("KB_SWAPPED", {captureLabel_, pressed.name(), movedTo, KeyCombo::fromCode(oldKey).name()});
  else
    ctx_.say("KB_SET", {captureLabel_, pressed.name()});
  openKeyBindings(capturePage_, captureItem_);
  return true;
}

} // namespace bc
