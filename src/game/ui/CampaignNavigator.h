// BlindCraft - automatic menu travel from MainMenu to a chosen campaign.
// SPDX-License-Identifier: MIT
#pragma once

#include <cstdint>

#include "../../platform/NativeInput.h"
#include "MenuView.h"

namespace bc::uiControls {

class CampaignNavigator {
 public:
  // Starts traveling to campaign 1..6 (0 cancels).
  void start(int number);

  // Clicks through intermediate screens toward the chosen campaign.
  // Returns true while the screen is passed through and needn't be spoken.
  bool travel(Context& ctx, NativeInput& input, const MenuView& v);

  // Records a manual campaign button press so MenuReader can detect failure.
  void noteCampaignPressed(uint64_t nowMs) { campaignPressMs_ = nowMs; }
  void clearCampaignPress() { campaignPressMs_ = 0; }
  void checkCampaignTimeout(Context& ctx);

 private:
  int campaign_ = 0;
  int travelStep_ = 0;
  uint64_t travelPressMs_ = 0;
  uint64_t campaignPressMs_ = 0;
};

}  // namespace bc::uiControls
