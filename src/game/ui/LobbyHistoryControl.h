// BlindCraft - UI controller for the multiplayer lobby chat history list.
// SPDX-License-Identifier: MIT
//
// Maintains an anchored speech cursor (MenuHistory) over rez\gluChat.bin's
// history list (index 11) without clicking or disturbing StarCraft's native
// focus, allowing Up/Down from the list and PageUp/PageDown from the lobby
// chat edit box (index 10). Never reads StarCraftMemory directly: MenuReader
// supplies both live snapshots and live lobby-screen verification.
#pragma once

#include <cstdint>
#include <string>

#include "../../core/MenuHistory.h"
#include "../../core/NativeKeyPolicy.h"
#include "MenuView.h"

namespace bc::uiControls {

class LobbyHistoryControl {
 public:
  // Synchronizes rows from the live lobby snapshot while preserving the cursor
  // across temporary modal overlays or transient pointer-read failures.
  void sync(Context& ctx, const MenuView& live);

  bool isHistoryList(const MenuView& shown, const DialogControl& c) const;
  bool isLobbyEdit(const MenuView& shown, const DialogControl& c) const;

  NativeKeyPolicy historyListPolicy() const { return NativeKeyPolicy::scopedVerticalMenuOnly(); }

  std::string valueText(const Context& ctx) const;
  std::string describe(const Context& ctx) const;

  // Handles a screen-scoped history navigation key (Up/Down on the history list
  // or PageUp/PageDown on the lobby edit field). `inLobbyNow` is verified by
  // MenuReader against StarCraftMemory so this control stays memory-agnostic.
  bool handleScopedKey(Context& ctx, const KeyEvent& k, NativeKeyPolicy activePolicy, bool inLobbyNow);

  void reset(Context& ctx);

 private:
  MenuHistory history_;
  uint32_t dialog_ = 0;
  uint32_t list_ = 0;
  bool available_ = false;
};

}  // namespace bc::uiControls
