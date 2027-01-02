// BlindCraft - StarCraft's own screens, read aloud and worked from the keyboard.
// SPDX-License-Identifier: MIT
//
// Thin orchestrator over StarCraft's front dialog snapshot (StarCraftMemory),
// schema/layout rules (MenuLayout), Win32 window messaging (NativeInput), and
// control/screen handlers in namespace bc::uiControls.
#pragma once

#include <cstdint>
#include <string>

#include "../core/MenuCursor.h"
#include "../core/MenuLayout.h"
#include "../core/NativeKeyPolicy.h"
#include "../platform/Dialogs.h"
#include "../platform/NativeInput.h"
#include "Context.h"
#include "ui/AutoMenuMonitor.h"
#include "ui/CampaignNavigator.h"
#include "ui/ComboControl.h"
#include "ui/EditControl.h"
#include "ui/ListControl.h"
#include "ui/LobbyHistoryControl.h"
#include "ui/MenuView.h"

namespace bc {

class MenuReader {
 public:
  static constexpr int kCampaigns = MenuLayout::kCampaignCount;

  explicit MenuReader(Context& ctx) : ctx_(ctx) {}

  // Once per frame at StarCraft's menus. `automatic` slows announcement while
  // BWAPI clicks through screens; `canRecoverAutoMenu` enables stall recovery
  // on Create/CreateMulti for StarCraft instances launched by BlindCraft.
  void menuFrame(bool automatic, bool canRecoverAutoMenu = false);
  // Once per frame during a match.
  void gameFrame();
  // Suspends screen reading (e.g. while BlindCraft's setup menu is open).
  void rest();
  // Resets auto_menu stall tracking (on disconnect, match entry, or restart).
  void resetRecovery();
  // True when BWAPI stayed stuck on Create/CreateMulti and F9 should preselect Manual.
  bool offerAutoMenuRecovery() const { return autoMenu_.recoveryOffered(); }
  // True while a native screen is being read and owns dialog keys.
  bool reading() const { return !shown_.items.empty(); }
  // True when a key polled during a match belongs to the native-screen layer
  // (either a live dialog key or a stale screen-scoped event to drop safely).
  bool ownsInGameKey(const KeyEvent& k, bool capturingKey) const;
  void key(const KeyEvent& k);
  // Post-key-drain hook (commits prepared native UI actions atomically after
  // queued keyboard events have been processed).
  void afterKeys();

  // Travels from MainMenu to campaign 1..6 (Rebel Yell .. Queen of Blades).
  void startCampaign(int number) { campaign_.start(number); }

 private:
  void tick(bool inMatch, uint64_t settleMs, uint64_t pollIntervalMs);
  void frame(bool inMatch, uint64_t settleMs);
  bool handleComboStep(const uiControls::ComboControl::StepResult& step, uiControls::MenuView& front);
  void show(uiControls::MenuView v);
  void update(uiControls::MenuView v);
  void focusChanged();

  std::string describe(size_t item) const;
  bool onlyText() const;

  void speakScreen(bool interrupt);
  void speakItem(bool interrupt = true);
  void move(int dir, bool usableOnly);
  void applyMove(CursorMove next, bool interrupt);
  void activate();
  void press(const DialogControl& c);
  NativeKeyPolicy wantedPolicy() const;
  const char* helpKeyForFocus() const;

  Context& ctx_;
  NativeInput input_;
  uiControls::ComboControl combo_;
  uiControls::EditControl edit_;
  uiControls::ListControl list_;
  uiControls::LobbyHistoryControl lobbyHistory_;
  uiControls::CampaignNavigator campaign_;
  uiControls::AutoMenuMonitor autoMenu_;

  uiControls::MenuView shown_;    // last announced screen snapshot
  size_t item_ = 0;
  uiControls::MenuView pending_;  // latest observed snapshot awaiting settle
  uint64_t movingSinceMs_ = 0, changedMs_ = 0;
  uint64_t lastLookMs_ = 0;
  bool acted_ = false;
  bool explained_ = false;
  bool frontCurrent_ = false;
};

}  // namespace bc
