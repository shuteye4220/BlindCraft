// SPDX-License-Identifier: MIT
#include "CampaignNavigator.h"

#include <algorithm>

#include "../../core/MenuLayout.h"
#include "ListControl.h"

namespace bc::uiControls {

void CampaignNavigator::start(int number) {
  campaign_ = number >= 1 && number <= MenuLayout::kCampaignCount ? number : 0;
  travelStep_ = 0;
  travelPressMs_ = 0;
}

void CampaignNavigator::checkCampaignTimeout(Context& ctx) {
  if (campaignPressMs_ && ctx.nowMs - campaignPressMs_ > 5000) {
    campaignPressMs_ = 0;
    ctx.audio.error();
    ctx.say("CAMPAIGN_NOT_STARTED");
  }
}

bool CampaignNavigator::travel(Context& ctx, NativeInput& input, const MenuView& v) {
  if (!campaign_) return false;
  const bool original = campaign_ <= 3;
  int step = 0, button = 0;
  if (v.name == MenuLayout::kMainMenu) {
    step = 1;
    button = MenuLayout::kMainSinglePlayer;
  } else if (v.name == MenuLayout::kGameTypeDialog && v.find(MenuLayout::kTypeOriginal) &&
             v.find(MenuLayout::kTypeExpansion)) {
    step = 2;
    button = original ? MenuLayout::kTypeOriginal : MenuLayout::kTypeExpansion;
  } else if (v.name == MenuLayout::kLogin) {
    // With a single player profile there is nothing to choose.
    step = 3;
    const auto list = std::find_if(v.items.begin(), v.items.end(),
                                   [&v](const DialogControl& c) { return ListControl::isSingleProfileShortcut(c, v.name); });
    if (list != v.items.end()) button = MenuLayout::kLoginOk;
  } else if (v.name == MenuLayout::kRaces) {
    step = 4;
    if ((v.screen == Screen::ExpansionCampaign) != original) button = MenuLayout::campaignButton(campaign_);
  } else {
    return false;  // a question for the player; resume afterwards
  }
  if (step < travelStep_) {  // the player navigated back: stop traveling
    campaign_ = 0;
    return false;
  }
  if (step > travelStep_) travelPressMs_ = 0;
  travelStep_ = step;
  const DialogControl* c = button ? v.find(button) : nullptr;
  const auto center = c ? MenuLayout::rectCenter(c->hotLayoutRect()) : std::nullopt;
  if (!center) {
    if (step != 3) campaign_ = 0;
    return false;
  }
  if (input.busy()) return true;
  if (travelPressMs_ == 0) {
    travelPressMs_ = ctx.nowMs;
  } else if (ctx.nowMs - travelPressMs_ < 4000) {
    return true;
  } else {
    campaign_ = 0;  // give up so the player can see where they are
    return false;
  }
  input.click(*center);
  return true;
}

}  // namespace bc::uiControls
