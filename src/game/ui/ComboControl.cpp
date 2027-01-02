// SPDX-License-Identifier: MIT
#include "ComboControl.h"

#include "../../core/KeyCombo.h"

namespace bc::uiControls {

std::optional<MenuLayout::Point> ComboControl::rowCenter(const DialogControl& c, int index) {
  const auto rows = MenuLayout::comboEntries(c.layoutRect(), c.rowHeight, (c.direction & 1) != 0);
  return MenuLayout::rowCenter({rows, c.firstShown, c.rowHeight, c.rowsShown,
                                static_cast<int>(c.entries.size())},
                               index);
}

NativeKeyPolicy ComboControl::keyPolicy() const {
  if (active_) {
    if (active_->transition.closing()) return NativeKeyPolicy::arrowsAndBlockEscape();
    return popupOpen_ ? NativeKeyPolicy::arrowsAndCancelEscape() : NativeKeyPolicy::arrowsAndActivate();
  }
  return NativeKeyPolicy::arrowsAndActivate();
}

std::string ComboControl::label(const Context& ctx, const MenuView& v, const DialogControl& c) const {
  std::vector<MenuLayout::StaticLabel> labels;
  if (c.text.empty()) {
    for (const auto& item : v.items)
      if (item.isText()) labels.push_back({item.layoutRect(), item.text});
  }
  const auto kind = MenuLayout::isCreateScreen(v.screen, v.name) ? MenuLayout::DialogKind::CreateGame
                                                                 : MenuLayout::DialogKind::Other;
  const auto field = MenuLayout::labelFor(kind, c.index, c.layoutRect(), labels);
  if (!field) return flowText(c.text);
  if (field->key.empty()) return flowText(field->text);
  if (field->player) return ctx.t(std::string(field->key), {arg(field->player)});
  return ctx.t(std::string(field->key));
}

std::string ComboControl::describe(const Context& ctx, const MenuView& v, const DialogControl& c) const {
  const auto name = label(ctx, v, c);
  std::string s = ctx.t("SCREEN_COMBO") + (name.empty() ? "" : ", " + name) + ", " + formatEntryValue(ctx, c);
  if (c.disabled() || c.entries.size() <= 1) s += ", " + ctx.t("SCREEN_UNAVAILABLE");
  return s;
}

bool ComboControl::handleKey(Context& ctx, NativeInput& input, const MenuView& shown, size_t item,
                             const KeyEvent& k) {
  if (!active_ && (shown.items.empty() || !shown.items[item].isCombo())) return false;
  switch (k.vk) {
    case vkey::Up:
    case vkey::Down:
    case vkey::Left:
    case vkey::Right:
    case vkey::Home:
    case vkey::End:
      startChange(ctx, input, shown, item, k.vk);
      return true;
    case vkey::Return:
    case vkey::Space:
      if (!k.repeat && !active_ && !shown.items.empty()) activate(ctx, shown.items[item]);
      return true;
    default:
      return true;
  }
}

void ComboControl::activate(Context& ctx, const DialogControl& c) const {
  if (c.disabled() || c.entries.size() <= 1) {
    ctx.audio.error();
    ctx.say("SCREEN_UNAVAILABLE");
  } else {
    ctx.sayText(formatEntryValue(ctx, c));
  }
}

void ComboControl::startChange(Context& ctx, NativeInput& input, const MenuView& shown, size_t item,
                               uint16_t vk) {
  if (active_ || input.busy() || !ctx.keys.isGameFocused()) return;
  const auto& c = shown.items[item];
  if (c.disabled() || c.comboOpen() || c.entries.size() <= 1 || c.current < 0) {
    ctx.audio.error();
    ctx.say("SCREEN_UNAVAILABLE");
    return;
  }
  const int count = static_cast<int>(c.entries.size());
  int target = 0;
  if (vk == vkey::End) target = count - 1;
  else if (vk != vkey::Home) {
    const bool next = vk == vkey::Down || vk == vkey::Right;
    target = (c.current + (next ? 1 : count - 1)) % count;
  }
  if (target == c.current) {
    ctx.sayText(formatEntryValue(ctx, c));
    return;
  }
  const auto point = MenuLayout::rectCenter(c.layoutRect());
  if (!point || !input.beginLockedClick(*point, ctx.keys.gameWindow(), NativeInput::ClickOwner::Combo)) {
    ctx.audio.error();
    ctx.say("SCREEN_COMBO_FAILED");
    return;
  }
  active_ = Transaction{shown.address, c.address, MenuCombo(target, c.current, ctx.nowMs)};
}

void ComboControl::cancel(NativeInput& input, int tab, const std::function<void(int)>& immediateTab) {
  if (!active_) return;
  if (tab) active_->tabs.push_back(tab);
  // Once closing, the native release is already queued: defer Tab until close finishes.
  if (active_->transition.closing()) return;
  pendingRelease_.reset();
  active_->transition.cancel();
  if (!input.isLockedPreparing(NativeInput::ClickOwner::Combo)) return;
  input.abortClick(NativeInput::ClickOwner::Combo);
  active_.reset();  // no WM_LBUTTONDOWN was posted yet
  popupOpen_ = false;
  if (tab && immediateTab) immediateTab(tab);
}

ComboControl::StepResult ComboControl::finish(NativeInput& input, StepResult::Kind kind) {
  StepResult out{kind, active_->control, std::move(active_->tabs)};
  active_.reset();
  pendingRelease_.reset();
  popupOpen_ = false;
  input.abortClick(NativeInput::ClickOwner::Combo);
  return out;
}

ComboControl::StepResult ComboControl::advance(Context& ctx, NativeInput& input, const MenuView& shown,
                                               const MenuView& front) {
  using Owner = NativeInput::ClickOwner;
  using Kind = StepResult::Kind;
  if (!active_) return {Kind::Idle, 0, {}};

  auto& op = *active_;
  const auto* c = front.address == op.dialog && front.same(shown) ? front.at(op.control) : nullptr;
  const auto* original = shown.at(op.control);
  if (!ctx.keys.isGameFocused() || ctx.keys.passthrough() || !c || !c->isCombo() || c->disabled() ||
      !original || c->entries != original->entries) {
    return finish(input, Kind::Cancelled);
  }
  if (!op.transition.closing() && !input.isLockedActive(Owner::Combo, ctx.keys.gameWindow())) {
    return finish(input, op.transition.cancelled() ? Kind::Cancelled : Kind::Failed);
  }

  if (input.isLockedPreparing(Owner::Combo)) {
    const auto point = MenuLayout::rectCenter(c->layoutRect());
    if (!c->comboOpen() && c->current == original->current && point &&
        input.isLockedPreparingAt(Owner::Combo, *point)) {
      return {Kind::InProgress, op.control, {}};
    }
    return finish(input, Kind::Failed);
  }

  // CTRL_TOP belongs to the same control. Transient hover highlight
  // (bSelectedIndex) is distinct from the committed choice (bCurrStr).
  popupOpen_ = c->comboOpen();
  const auto point = popupOpen_ ? rowCenter(*c, op.transition.destination()) : std::nullopt;
  const auto geometry =
      popupOpen_ ? std::optional<MenuCombo::Popup>{{c->firstShown, c->rowsShown,
                                                    static_cast<int>(c->entries.size()), c->selected,
                                                    point.has_value()}}
                 : std::nullopt;
  const auto action = op.transition.observe(ctx.nowMs, popupOpen_ ? std::nullopt : std::optional<int>(c->current),
                                            geometry);
  switch (action) {
    case MenuCombo::Action::Wait:
      return {Kind::InProgress, op.control, {}};
    case MenuCombo::Action::Move:
      if (point && input.dragLocked(Owner::Combo, *point)) return {Kind::InProgress, op.control, {}};
      break;
    case MenuCombo::Action::ScrollUp:
    case MenuCombo::Action::ScrollDown: {
      // Holding the pointer just past the first/last row drives native drag-scroll.
      const auto spot = MenuLayout::comboScrollPoint(c->layoutRect(), c->rowHeight, (c->direction & 1) != 0,
                                                     action == MenuCombo::Action::ScrollUp);
      if (spot && input.dragLocked(Owner::Combo, *spot)) return {Kind::InProgress, op.control, {}};
      break;
    }
    case MenuCombo::Action::Release:
      if (input.isLockedHolding(Owner::Combo) && point) {
        pendingRelease_ = point;
        return {Kind::InProgress, op.control, {}};
      }
      break;
    case MenuCombo::Action::Done:
      return finish(input, Kind::Done);
    case MenuCombo::Action::Cancelled:
      return finish(input, Kind::Cancelled);
    case MenuCombo::Action::Failed:
      break;
  }
  return finish(input, Kind::Failed);
}

void ComboControl::flushRelease(Context& ctx, NativeInput& input) {
  if (!active_ || !pendingRelease_) return;
  const auto point = *pendingRelease_;
  pendingRelease_.reset();
  if (!input.isLockedHolding(NativeInput::ClickOwner::Combo)) return;
  // Release atomically under KeyboardHook's mutex without calling back into
  // KeyboardHook: NativeInput::releaseLocked verifies the locked foreground HWND directly.
  if (!ctx.keys.commitNativeAction(
          NativeKeyPolicy::arrowsAndCancelEscape(), NativeKeyPolicy::arrowsAndBlockEscape(),
          [&] { return input.releaseLocked(NativeInput::ClickOwner::Combo, point); })) {
    return;
  }
  active_->transition.released();
}

void ComboControl::refreshFocused(Context& ctx, DialogControl& focused, const DialogControl* live) const {
  if (!focused.isCombo() || !live || !live->isCombo()) return;
  // Preserve last announced value while hover highlight is transient or unreadable.
  if (live->comboOpen() || live->current < 0) {
    focused.flags = live->flags;
    return;
  }
  const bool changed = formatEntryValue(ctx, focused) != formatEntryValue(ctx, *live);
  focused = *live;
  if (changed && ctx.keys.isGameFocused() && !ctx.keys.passthrough())
    ctx.sayText(formatEntryValue(ctx, focused));
}

void ComboControl::preserveCommitted(const DialogControl& before, DialogControl& after) {
  if (before.isCombo() && after.isCombo() && (after.comboOpen() || after.current < 0)) {
    after = before;
  }
}

void ComboControl::reset() {
  active_.reset();
  pendingRelease_.reset();
  popupOpen_ = false;
}

}  // namespace bc::uiControls
