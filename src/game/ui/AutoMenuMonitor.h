// BlindCraft - monitor for BWAPI [auto_menu] stalls on Create / CreateMulti.
// SPDX-License-Identifier: MIT
//
// BWAPI's external client cannot suspend AutoMenuManager once StarCraft is
// running. This component tracks when BWAPI owns Create/CreateMulti, detects
// prolonged stalls via AutoMenuRecovery, announces F9 Manual recovery once
// when focused, and answers F1 help requests during the stall.
#pragma once

#include "../../core/AutoMenuRecovery.h"
#include "../../core/MenuLayout.h"
#include "../Context.h"

namespace bc::uiControls {

class AutoMenuMonitor {
 public:
  // Updates stall tracking for the current menu frame. Returns true while
  // BWAPI owns Create/CreateMulti and native screen reading should pause.
  bool update(Context& ctx, bool canRecoverAutoMenu, bool atMenus, Screen screen);

  // Announces stall recovery once when the game window is focused.
  void announceIfStalled(Context& ctx);

  // Speaks recovery instructions on F1 while Create/CreateMulti is stalled.
  void handleKey(Context& ctx, const KeyEvent& k) const;

  bool active() const { return automaticCreate_; }
  bool recoveryOffered() const { return recoveryOffered_; }
  void clearActive() { automaticCreate_ = false; }

  void reset();

 private:
  AutoMenuRecovery recovery_;
  bool automaticCreate_ = false;
  bool recoveryOffered_ = false;
  bool recoveryAnnounced_ = false;
};

}  // namespace bc::uiControls
