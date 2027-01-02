// SPDX-License-Identifier: MIT
#include "MenuReader.h"

#include <algorithm>
#include <vector>

#include "../core/KeyCombo.h"
#include "ui/DialogFormatter.h"

namespace bc {

// ---- frame loop

bool MenuReader::handleComboStep(const uiControls::ComboControl::StepResult& step,
                                 uiControls::MenuView& front) {
  using Kind = uiControls::ComboControl::StepResult::Kind;
  if (step.kind == Kind::InProgress) return true;
  if (step.kind == Kind::Idle) return false;

  const auto it = std::find_if(front.items.begin(), front.items.end(), [&step](const DialogControl& c) {
    return c.address == step.control && c.isCombo();
  });
  const bool sameDialog = front.same(shown_) && it != front.items.end();
  if (sameDialog) {
    if (step.kind != Kind::Done && !shown_.items.empty()) {
      combo_.refreshFocused(ctx_, shown_.items[item_], front.at(shown_.items[item_].address));
    }
    item_ = static_cast<size_t>(it - front.items.begin());
    pending_ = front;
    shown_ = std::move(front);
    frontCurrent_ = true;
    if (step.kind == Kind::Done) {
      ctx_.audio.menuMove();
      ctx_.sayText(uiControls::formatEntryValue(ctx_, shown_.items[item_]));
    }
    if (!step.deferredTabs.empty() && !ctx_.keys.passthrough() && ctx_.keys.isGameFocused()) {
      applyMove(moveCursor(shown_.items.size(), item_, step.deferredTabs,
                           [this](size_t i) { return uiControls::MenuView::usable(shown_.items[i]); }),
                step.kind != Kind::Done);
    }
  }
  if (step.kind == Kind::Failed) {
    if (ctx_.log) ctx_.log("Native combo change failed in " + shown_.name + ": waiting for popup or selection");
    if (ctx_.keys.isGameFocused()) {
      ctx_.audio.error();
      ctx_.say("SCREEN_COMBO_FAILED", {}, step.deferredTabs.empty());
    }
  }
  return sameDialog;
}

void MenuReader::frame(bool inMatch, uint64_t settleMs) {
  std::vector<GameDialog> dialogs;
  const bool atMenus = !inMatch && ctx_.starcraft.mode() == GameMode::Menus;
  const Screen screen = atMenus ? ctx_.starcraft.screen() : Screen::Unknown;
  if (atMenus || inMatch) {
    dialogs = ctx_.starcraft.dialogs([inMatch](const GameDialog& d) {
      if (!d.visible() || d.name == MenuLayout::kTitleDialog) return false;
      return !inMatch || !MenuLayout::isInMatchHudDialog(d.name);
    });
  }
  uiControls::MenuView v = uiControls::DialogFormatter::buildView(dialogs, inMatch, screen);
  frontCurrent_ = v.same(shown_);
  lobbyHistory_.sync(ctx_, v);

  if (combo_.active() && handleComboStep(combo_.advance(ctx_, input_, shown_, v), v)) return;
  if (frontCurrent_ && !shown_.items.empty()) {
    combo_.refreshFocused(ctx_, shown_.items[item_], v.at(shown_.items[item_].address));
  }
  if (frontCurrent_ || input_.hasOwner(NativeInput::ClickOwner::Edit)) {
    edit_.sync(ctx_, input_, shown_, item_, v);
  }

  const uint64_t now = ctx_.nowMs;
  bool changed = !v.same(pending_) || v.items.size() != pending_.items.size();
  for (size_t i = 0; !changed && i < v.items.size(); ++i) {
    const DialogControl &a = v.items[i], &b = pending_.items[i];
    changed = a.address != b.address || a.text != b.text || a.checked != b.checked || a.selected != b.selected ||
              a.current != b.current || a.comboOpen() != b.comboOpen() || a.disabled() != b.disabled() ||
              a.entries != b.entries || a.layoutRect() != b.layoutRect();
  }
  if (changed) {
    if (!v.same(pending_) || now - changedMs_ >= settleMs) movingSinceMs_ = now;
    changedMs_ = now;
  }
  pending_ = v;
  const uint64_t patience = settleMs + (v.name == MenuLayout::kScore ? 8000 : 1500);
  if (now - changedMs_ < settleMs && now - movingSinceMs_ < patience) return;
  if (v.items.empty()) {
    if (!shown_.items.empty()) {
      shown_ = {};
      focusChanged();
    }
    return;
  }
  if (campaign_.travel(ctx_, input_, v)) {
    shown_ = {};
    return;
  }
  if (v.same(shown_)) update(std::move(v));
  else show(std::move(v));
  frontCurrent_ = true;
  edit_.sync(ctx_, input_, shown_, item_, shown_);
}

void MenuReader::tick(bool inMatch, uint64_t settleMs, uint64_t pollIntervalMs) {
  if (input_.needsEarlyPoll(ctx_.nowMs, combo_.active()) || ctx_.nowMs - lastLookMs_ >= pollIntervalMs) {
    lastLookMs_ = ctx_.nowMs;
    frame(inMatch, settleMs);
  }
  if (input_.busy()) {
    input_.work(ctx_.nowMs, ctx_.keys.gameWindow(), combo_.active(), ctx_.keys.passthrough());
  }
  ctx_.keys.setNativeKeyPolicy(wantedPolicy());
}

void MenuReader::menuFrame(bool automatic, bool canRecoverAutoMenu) {
  const bool atMenus = ctx_.starcraft.mode() == GameMode::Menus;
  const Screen screen = atMenus ? ctx_.starcraft.screen() : Screen::Unknown;
  if (autoMenu_.update(ctx_, canRecoverAutoMenu, atMenus, screen)) {
    // BWAPI's external client cannot suspend AutoMenuManager. Suspend native
    // clicks while BWAPI owns Create/CreateMulti and offer F9 recovery if stalled.
    if (reading()) rest();
    ctx_.keys.setNativeKeyPolicy(NativeKeyPolicy::focusBlocked());
    autoMenu_.announceIfStalled(ctx_);
    return;
  }
  tick(false, automatic ? 1500 : 150, 30);
}

void MenuReader::gameFrame() {
  autoMenu_.clearActive();
  tick(true, 250, combo_.active() ? 30u : 100u);
}

void MenuReader::rest() {
  shown_ = {};
  pending_ = {};
  input_.abortClick();
  combo_.reset();
  frontCurrent_ = false;
  lobbyHistory_.reset(ctx_);
  focusChanged();
  acted_ = false;
  ctx_.keys.setNativeKeyPolicy(NativeKeyPolicy::none());
}

void MenuReader::resetRecovery() { autoMenu_.reset(); }

bool MenuReader::ownsInGameKey(const KeyEvent& k, bool capturingKey) const {
  if (k.kind != KeyEvent::Kind::Key) return false;
  if (k.screenScoped) return true;
  return !capturingKey && reading();
}

void MenuReader::afterKeys() { combo_.flushRelease(ctx_, input_); }

void MenuReader::focusChanged() {
  input_.abortClick(NativeInput::ClickOwner::Edit);
  edit_.reset();
  ctx_.keys.invalidateKeyRepeats();
}

NativeKeyPolicy MenuReader::wantedPolicy() const {
  if (autoMenu_.active()) return NativeKeyPolicy::focusBlocked();
  if (shown_.items.empty()) return NativeKeyPolicy::none();
  if (combo_.active()) return combo_.keyPolicy();
  if (!frontCurrent_) return NativeKeyPolicy::none();
  const DialogControl& c = shown_.items[item_];
  if (c.isCombo()) return combo_.keyPolicy();
  if (lobbyHistory_.isHistoryList(shown_, c)) return lobbyHistory_.historyListPolicy();
  if (c.isListBox()) return list_.keyPolicy(c, shown_.name);
  if (uiControls::EditControl::isEditableField(c)) return edit_.keyPolicy(lobbyHistory_.isLobbyEdit(shown_, c));
  return NativeKeyPolicy::buttons();
}

const char* MenuReader::helpKeyForFocus() const {
  if (combo_.active()) return "SCREEN_HELP_COMBO";
  const DialogControl& c = shown_.items[item_];
  if (c.isCombo()) return "SCREEN_HELP_COMBO";
  if (lobbyHistory_.isHistoryList(shown_, c)) return "SCREEN_HELP_LOBBY_HISTORY";
  if (uiControls::EditControl::isEditableField(c)) return edit_.helpKey(lobbyHistory_.isLobbyEdit(shown_, c));
  if (uiControls::ListControl::usesNativeListKeys(c, shown_.name)) return "SCREEN_HELP_TYPING";
  return "SCREEN_HELP";
}

// ---- speech and announcements

std::string MenuReader::describe(size_t item) const {
  const DialogControl& c = shown_.items[item];
  if (c.isCombo()) return combo_.describe(ctx_, shown_, c);
  if (c.isListBox()) {
    return lobbyHistory_.isHistoryList(shown_, c) ? lobbyHistory_.describe(ctx_) : list_.describe(ctx_, c);
  }
  if (c.type == DialogControl::Type::Edit) return edit_.describe(ctx_, c);

  std::string s = uiControls::DialogFormatter::controlLabel(ctx_, shown_, c, combo_);
  if (c.isOption()) s += ", " + ctx_.t(c.checked ? "SCREEN_CHECKED" : "SCREEN_NOT_CHECKED");
  if (c.disabled() && !c.isText()) s += ", " + ctx_.t("SCREEN_UNAVAILABLE");
  if (!s.empty() && s.back() == '.') s.pop_back();
  if (shown_.items.size() > 1)
    s += ", " + ctx_.t("MENU_POSITION", {arg(item + 1), arg(shown_.items.size())});
  return s;
}

bool MenuReader::onlyText() const {
  return std::none_of(shown_.items.begin(), shown_.items.end(), uiControls::MenuView::usable);
}

void MenuReader::speakScreen(bool interrupt) {
  std::string head = uiControls::DialogFormatter::screenTitle(ctx_, shown_);
  const std::string body = uiControls::DialogFormatter::spokenTexts(shown_);
  if (!head.empty() && !body.empty()) head += ". ";
  head += body;
  if (!head.empty()) {
    ctx_.sayText(head, interrupt);
    interrupt = false;
  }
  if (onlyText()) {
    if (!explained_ || acted_) ctx_.announce("SCREEN_ENTER_GOES_ON");
  } else {
    speakItem(interrupt);
  }
}

void MenuReader::speakItem(bool interrupt) { ctx_.sayText(describe(item_), interrupt); }

void MenuReader::show(uiControls::MenuView v) {
  const bool interrupt = acted_;
  shown_ = std::move(v);
  item_ = uiControls::DialogFormatter::initialFocus(shown_);
  focusChanged();
  campaign_.clearCampaignPress();
  speakScreen(interrupt);
  if (!explained_ && !onlyText()) {
    explained_ = true;
    ctx_.announce("SCREEN_KEYS");
  }
  acted_ = false;
}

void MenuReader::update(uiControls::MenuView v) {
  const uiControls::MenuView old = std::move(shown_);
  const uint32_t focus = old.items[item_].address;
  shown_ = std::move(v);
  campaign_.checkCampaignTimeout(ctx_);

  std::string news;
  for (const DialogControl& c : shown_.items) {
    if (!c.isText() || uiControls::DialogFormatter::isQuietText(shown_, c)) continue;
    const DialogControl* before = old.at(c.address);
    if (!before || before->text != c.text) news += c.text + "\n";
  }
  const auto sayNews = [&] {
    if (!news.empty()) ctx_.sayText(uiControls::flowText(news), false);
  };

  size_t at = 0;
  while (at < shown_.items.size() && shown_.items[at].address != focus) ++at;
  if (at == shown_.items.size()) {
    item_ = uiControls::DialogFormatter::initialFocus(shown_);
    focusChanged();
    if (!onlyText()) speakItem(false);
    sayNews();
    return;
  }
  item_ = at;
  const DialogControl& before = *old.at(focus);
  uiControls::ComboControl::preserveCommitted(before, shown_.items[item_]);
  const DialogControl& c = shown_.items[item_];
  if (c.isOption() && c.checked != before.checked) {
    ctx_.say(c.checked ? "SCREEN_CHECKED" : "SCREEN_NOT_CHECKED");
  } else if (c.isListBox() && !lobbyHistory_.isHistoryList(shown_, c)) {
    list_.speakChange(ctx_, before, c);
  } else if (c.type == DialogControl::Type::Edit) {
    edit_.speakChange(ctx_, before, c);
  }
  sayNews();
}

// ---- keyboard dispatch

void MenuReader::key(const KeyEvent& k) {
  if (k.kind != KeyEvent::Kind::Key || k.alt || k.ctrl || !ctx_.keys.isGameFocused() ||
      ctx_.keys.passthrough() || (k.shift && k.vk != vkey::Tab)) {
    return;
  }
  if (autoMenu_.active()) {
    autoMenu_.handleKey(ctx_, k);
    return;
  }
  if (shown_.items.empty() || (!frontCurrent_ && !combo_.active())) return;

  const NativeKeyPolicy policy = wantedPolicy();
  if (k.screenScoped) {
    const bool inLobbyNow =
        ctx_.starcraft.mode() == GameMode::Menus && ctx_.starcraft.screen() == Screen::Lobby;
    if (inLobbyNow) acted_ = true;
    lobbyHistory_.handleScopedKey(ctx_, k, policy, inLobbyNow);
    return;
  }

  acted_ = true;
  switch (k.vk) {
    case vkey::F1:
      ctx_.say(helpKeyForFocus());
      return;
    case vkey::F2:
      speakScreen(true);
      return;
    case vkey::Tab:
      if (combo_.active()) combo_.cancel(input_, k.shift ? -1 : 1, [this](int d) { move(d, true); });
      else move(k.shift ? -1 : 1, true);
      return;
    case vkey::Escape:
      if (combo_.active() && combo_.popupOpen()) combo_.cancel(input_, 0, nullptr);
      return;
    default:
      break;
  }

  if (combo_.handleKey(ctx_, input_, shown_, item_, k)) return;

  // Only standard Buttons controls handle Up/Down/Home/End/Return/Space here.
  if (!policy.verticalArrows || policy.scopeControlKeys) return;
  switch (k.vk) {
    case vkey::Down:
      move(1, false);
      return;
    case vkey::Up:
      move(-1, false);
      return;
    case vkey::Home:
    case vkey::End:
      item_ = k.vk == vkey::Home ? 0 : shown_.items.size() - 1;
      focusChanged();
      ctx_.keys.setNativeKeyPolicy(wantedPolicy());
      ctx_.audio.menuMove();
      speakItem();
      return;
    case vkey::Return:
    case vkey::Space:
      if (!k.repeat) activate();
      return;
    default:
      return;
  }
}

void MenuReader::move(int dir, bool usableOnly) {
  const int directions[] = {dir};
  applyMove(moveCursor(shown_.items.size(), item_, directions, [this, usableOnly](size_t i) {
              return !usableOnly || uiControls::MenuView::usable(shown_.items[i]);
            }),
            true);
}

void MenuReader::applyMove(CursorMove next, bool interrupt) {
  const size_t before = item_;
  item_ = next.index;
  if (item_ != before) focusChanged();
  ctx_.keys.setNativeKeyPolicy(wantedPolicy());
  if (next.wrapped) ctx_.audio.menuWrap();
  else ctx_.audio.menuMove();
  speakItem(interrupt);
}

void MenuReader::activate() {
  if (onlyText()) {
    if (const auto center = MenuLayout::rectCenter(shown_.bounds)) input_.click(*center);
    return;
  }
  const DialogControl& c = shown_.items[item_];
  if (c.isText()) {
    speakItem();
    return;
  }
  if (c.disabled()) {
    ctx_.audio.error();
    ctx_.say("SCREEN_UNAVAILABLE");
    return;
  }
  if (c.isListBox() && list_.activate(ctx_, shown_, c, [this](const DialogControl& b) { press(b); })) {
    return;
  }
  press(c);
}

void MenuReader::press(const DialogControl& c) {
  const auto center = MenuLayout::rectCenter(c.hotLayoutRect());
  if (!center) {
    ctx_.audio.error();
    return;
  }
  ctx_.audio.select();
  if (shown_.name == MenuLayout::kRaces && MenuLayout::campaignOf(shown_.screen, c.index)) {
    campaign_.noteCampaignPressed(ctx_.nowMs);
  }
  input_.click(*center);
}

}  // namespace bc
