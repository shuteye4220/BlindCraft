// SPDX-License-Identifier: MIT
#include "EditControl.h"

#include "../../core/MenuLayout.h"

namespace bc::uiControls {

bool EditControl::isEditableField(const DialogControl& c) {
  return c.type == DialogControl::Type::Edit && !c.disabled();
}

NativeKeyPolicy EditControl::keyPolicy(bool isLobbyChatEdit) const {
  if (!active_) return NativeKeyPolicy::focusBlocked();
  return isLobbyChatEdit ? NativeKeyPolicy::scopedPageNavMenuOnly() : NativeKeyPolicy::typing();
}

const char* EditControl::helpKey(bool isLobbyChatEdit) const {
  if (!active_) return "SCREEN_HELP_FOCUS_PENDING";
  return isLobbyChatEdit ? "SCREEN_HELP_LOBBY_EDIT" : "SCREEN_HELP_TYPING";
}

std::string EditControl::describe(const Context& ctx, const DialogControl& c) const {
  return ctx.t("SCREEN_EDIT", {c.text.empty() ? ctx.t("SCREEN_EDIT_EMPTY") : c.text});
}

void EditControl::sync(Context& ctx, NativeInput& input, const MenuView& shown, size_t item,
                       const MenuView& live) {
  using Owner = NativeInput::ClickOwner;
  active_ = false;
  if (shown.items.empty()) return;
  const auto& c = shown.items[item];
  const auto* current = live.same(shown) ? live.at(c.address) : nullptr;
  if (!current || !isEditableField(*current) || ctx.keys.passthrough() || !ctx.keys.isGameFocused()) {
    input.abortClick(Owner::Edit);
    attempt_.reset();
    return;
  }
  if (current->editActive()) {
    active_ = true;
    // Abort only while preparing (before WM_LBUTTONDOWN); if step 3 is already
    // holding the button, let NativeInput::work() finish pairing WM_LBUTTONUP.
    if (input.isLockedPreparing(Owner::Edit)) input.abortClick(Owner::Edit);
    attempt_.reset();
    return;
  }
  const auto point = MenuLayout::rectCenter(current->layoutRect());
  // Discard any queued Edit click whose target moved while StarCraft slid the dialog.
  if (input.hasOwner(Owner::Edit) && (!point || !input.isLockedTargeting(Owner::Edit, *point))) {
    input.abortClick(Owner::Edit);
  }
  if (attempt_.timedOut(ctx.nowMs)) {
    input.abortClick(Owner::Edit);
    ctx.audio.error();
    ctx.say("SCREEN_FOCUS_UNAVAILABLE");
  }
  if (!attempt_.canStart() || input.busy()) return;
  const bool posted = point && input.beginLockedClick(*point, ctx.keys.gameWindow(), Owner::Edit);
  attempt_.begin(ctx.nowMs, posted);
  if (!posted) {
    ctx.audio.error();
    ctx.say("SCREEN_FOCUS_UNAVAILABLE");
  }
}

void EditControl::speakChange(Context& ctx, const DialogControl& before, const DialogControl& after) const {
  if (after.text == before.text) return;
  if (after.text.size() > before.text.size() && startsWith(after.text, before.text))
    ctx.sayText(after.text.substr(before.text.size()));
  else
    ctx.sayText(after.text.empty() ? ctx.t("SCREEN_EDIT_EMPTY") : after.text);
}

void EditControl::reset() {
  active_ = false;
  attempt_.reset();
}

}  // namespace bc::uiControls
