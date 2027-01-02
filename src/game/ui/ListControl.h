// BlindCraft - UI controller for standard StarCraft 1.16.1 native List boxes.
// SPDX-License-Identifier: MIT
#pragma once

#include <functional>
#include <string>

#include "../../core/NativeKeyPolicy.h"
#include "MenuView.h"

namespace bc::uiControls {

class ListControl {
 public:
  // True when Login shows a single profile name and Enter should press OK.
  static bool isSingleProfileShortcut(const DialogControl& c, const std::string& screenName);

  // True when a List delegates navigation keys directly to StarCraft.
  static bool usesNativeListKeys(const DialogControl& c, const std::string& screenName);

  // Standard enabled lists delegate arrow/Enter keys directly to StarCraft;
  // single-profile Login keeps BlindCraft's Buttons policy so Enter presses OK.
  NativeKeyPolicy keyPolicy(const DialogControl& c, const std::string& screenName) const;

  std::string describe(const Context& ctx, const DialogControl& c) const;

  // Handles Enter/Space on a single-profile Login list; returns true if handled.
  bool activate(Context& ctx, const MenuView& shown, const DialogControl& c,
                const std::function<void(const DialogControl&)>& pressButton) const;

  // Announces newly selected row when StarCraft updates `selected`.
  void speakChange(Context& ctx, const DialogControl& before, const DialogControl& after) const;
};

}  // namespace bc::uiControls
