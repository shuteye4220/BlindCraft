// SPDX-License-Identifier: MIT
#include "ListControl.h"

#include "../../core/MenuLayout.h"

namespace bc::uiControls {

bool ListControl::isSingleProfileShortcut(const DialogControl& c, const std::string& screenName) {
  return c.isListBox() && screenName == MenuLayout::kLogin && c.entries.size() == 1;
}

bool ListControl::usesNativeListKeys(const DialogControl& c, const std::string& screenName) {
  return c.isListBox() && !c.disabled() && !isSingleProfileShortcut(c, screenName);
}

NativeKeyPolicy ListControl::keyPolicy(const DialogControl& c, const std::string& screenName) const {
  return usesNativeListKeys(c, screenName) ? NativeKeyPolicy::typing() : NativeKeyPolicy::buttons();
}

std::string ListControl::describe(const Context& ctx, const DialogControl& c) const {
  return ctx.t("SCREEN_LIST") + ", " + formatEntryValue(ctx, c);
}

bool ListControl::activate(Context& ctx, const MenuView& shown, const DialogControl& c,
                           const std::function<void(const DialogControl&)>& pressButton) const {
  if (!isSingleProfileShortcut(c, shown.name)) return false;
  const auto* ok = shown.find(MenuLayout::kLoginOk);
  if (ok && ok->isButton() && !ok->disabled()) pressButton(*ok);
  else ctx.audio.error();
  return true;
}

void ListControl::speakChange(Context& ctx, const DialogControl& before, const DialogControl& after) const {
  if (after.selected != before.selected && after.selected >= 0) ctx.sayText(formatEntryValue(ctx, after));
}

}  // namespace bc::uiControls
