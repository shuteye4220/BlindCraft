// SPDX-License-Identifier: MIT
#include "AutoMenuMonitor.h"

#include <optional>

#include "../../core/KeyCombo.h"

namespace bc::uiControls {

bool AutoMenuMonitor::update(Context& ctx, bool canRecoverAutoMenu, bool atMenus, Screen screen) {
  std::optional<Screen> createScreen;
  if (canRecoverAutoMenu && atMenus && MenuLayout::isCreateScreen(screen, "")) {
    createScreen = screen;
  }
  automaticCreate_ = createScreen.has_value();
  recoveryOffered_ = recovery_.observe(ctx.nowMs, createScreen);
  if (!recoveryOffered_) recoveryAnnounced_ = false;
  return automaticCreate_;
}

void AutoMenuMonitor::announceIfStalled(Context& ctx) {
  if (!recoveryOffered_ || recoveryAnnounced_ || !ctx.keys.isGameFocused()) return;
  recoveryAnnounced_ = true;
  if (ctx.log) ctx.log("BWAPI still on Create; offering a restart with auto_menu OFF");
  ctx.say("SETUP_AUTO_MENU_STALLED", {ctx.t("SETUP_MANUAL")});
}

void AutoMenuMonitor::handleKey(Context& ctx, const KeyEvent& k) const {
  if (!k.screenScoped && k.vk == vkey::F1 && recoveryOffered_) {
    ctx.say("SETUP_AUTO_MENU_STALLED", {ctx.t("SETUP_MANUAL")});
  }
}

void AutoMenuMonitor::reset() {
  recovery_.reset();
  automaticCreate_ = false;
  recoveryOffered_ = false;
  recoveryAnnounced_ = false;
}

}  // namespace bc::uiControls
