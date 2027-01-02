// SPDX-License-Identifier: MIT
#include "LobbyHistoryControl.h"

#include "../../core/KeyCombo.h"
#include "../../core/MenuLayout.h"

namespace bc::uiControls {

void LobbyHistoryControl::sync(Context& ctx, const MenuView& live) {
  const auto* list =
      MenuLayout::isLobbyScreen(live.screen, live.name) ? live.find(MenuLayout::kLobbyHistory) : nullptr;
  if (!list || !list->isListBox()) list = nullptr;
  available_ = list != nullptr;
  // A modal over the same lobby may hide the list temporarily without leaving the room.
  if (!list && live.screen == Screen::Lobby) return;
  const uint32_t dialog = list ? live.address : 0;
  const uint32_t control = list ? list->address : 0;
  if (dialog_ != dialog || list_ != control) {
    history_ = {};
    dialog_ = dialog;
    list_ = control;
    ctx.keys.invalidateKeyRepeats();
    ctx.keys.invalidateScreenEvents();
  }
  if (list && list->entriesReadable) history_.update(list->entries);
}

bool LobbyHistoryControl::isHistoryList(const MenuView& shown, const DialogControl& c) const {
  return available_ && dialog_ == shown.address && c.address == list_;
}

bool LobbyHistoryControl::isLobbyEdit(const MenuView& shown, const DialogControl& c) const {
  return available_ && dialog_ == shown.address && c.index == MenuLayout::kLobbyEdit;
}

std::string LobbyHistoryControl::valueText(const Context& ctx) const {
  const auto at = history_.position();
  if (!at) return ctx.t("SCREEN_LIST_EMPTY");
  return flowText(history_.row(*at)) + ", " + ctx.t("MENU_POSITION", {arg(*at + 1), arg(history_.size())});
}

std::string LobbyHistoryControl::describe(const Context& ctx) const {
  return ctx.t("SCREEN_LOBBY_HISTORY") + ", " + valueText(ctx);
}

bool LobbyHistoryControl::handleScopedKey(Context& ctx, const KeyEvent& k, NativeKeyPolicy activePolicy,
                                          bool inLobbyNow) {
  if (!k.screenScoped) return false;
  if (!activePolicy.scopeControlKeys || !activePolicy.menuOnly || !ctx.keys.currentScreenEvent(k) || !inLobbyNow) {
    return true;  // drop stale or mismatched scoped key safely
  }
  if (activePolicy.verticalArrows && (k.vk == vkey::Up || k.vk == vkey::Down)) {
    history_.move(k.vk == vkey::Up);
  } else if (activePolicy.pageNav && (k.vk == vkey::PageUp || k.vk == vkey::PageDown)) {
    history_.move(k.vk == vkey::PageUp);
  } else {
    return true;
  }
  ctx.sayText(valueText(ctx));
  return true;
}

void LobbyHistoryControl::reset(Context& ctx) {
  available_ = false;
  if (dialog_ || list_) {
    history_ = {};
    dialog_ = 0;
    list_ = 0;
    ctx.keys.invalidateKeyRepeats();
    ctx.keys.invalidateScreenEvents();
  }
}

}  // namespace bc::uiControls
