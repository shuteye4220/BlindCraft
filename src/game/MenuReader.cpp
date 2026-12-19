// SPDX-License-Identifier: MIT
#include "MenuReader.h"

#include <algorithm>
#include <cctype>

#include "../platform/Launcher.h"

namespace bc {

namespace {

constexpr uint32_t kCancelButton = 0x40, kDefaultButton = 0x80000;
constexpr uint64_t kClickStepMs = 50;

// Dialog names and control numbers are StarCraft's own (rez\*.bin).
constexpr const char* kMainMenu = "MainMenu";
constexpr int kMainSinglePlayer = 3;
constexpr const char* kGameType = "Delete";  // the box that asks "Original or Expansion"
constexpr int kTypeOriginal = 6, kTypeExpansion = 7;
constexpr const char* kLogin = "Login";
constexpr int kLoginOk = 4;
constexpr const char* kRaces = "RaceSelection";
constexpr const char* kScore = "End";
constexpr int kScoreColumns[] = {10, 11, 12, 8};                  // the headings
constexpr int kScoreFirstRow = 14, kScoreRowStep = 6, kScoreRows = 8;  // name, then a number per column

// A campaign's button on the race screen.
int campaignButton(int campaign) {
  static const int buttons[] = {7, 8, 6, 6, 7, 8};
  return buttons[campaign - 1];
}

// ... and the other way round; 0 for any other button.
int campaignOf(Screen screen, int button) {
  const int first = screen == Screen::ExpansionCampaign ? 4 : 1;
  for (int c = first; c < first + 3; ++c)
    if (campaignButton(c) == button) return c;
  return 0;
}

bool isBriefing(Screen s) {
  return s == Screen::BriefingTerran || s == Screen::BriefingZerg || s == Screen::BriefingProtoss;
}

// One line of speech from several of text: a pause where one sentence or
// heading ends, none where a sentence only wraps.
std::string flow(const std::string& text) {
  std::string out;
  size_t from = 0;
  while (from <= text.size()) {
    const size_t end = std::min(text.find('\n', from), text.size());
    const bool indented = from < text.size() && text[from] == ' ';
    const std::string line = trim(text.substr(from, end - from));
    from = end + 1;
    if (line.empty()) continue;
    if (!out.empty()) {
      const bool ended = std::ispunct(static_cast<unsigned char>(out.back())) != 0;
      const bool wraps = indented || std::islower(static_cast<unsigned char>(line.front())) != 0;
      out += ended || wraps ? " " : ". ";
    }
    out += line;
  }
  return out;
}

bool equal(const RECT& a, const RECT& b) {
  return a.left == b.left && a.top == b.top && a.right == b.right && a.bottom == b.bottom;
}

}  // namespace

// ---- what is on the screen

MenuReader::View MenuReader::look(bool inMatch) const {
  View v;
  // Not at the menus: a film, a mission loading.
  if (!inMatch && ctx_.starcraft.mode() != GameMode::Menus) return v;
  const auto notPanel = [](const GameDialog& d) {
    // The map screen's own panels are dialogs too.
    return d.visible() && !startsWith(d.name, "Stat") && d.name != "Minimap" && d.name != "TextBox";
  };
  // The title picture goes away by itself.
  const auto visible = [](const GameDialog& d) { return d.visible() && d.name != "TitleDlg"; };
  auto dialogs = inMatch ? ctx_.starcraft.dialogs(notPanel) : ctx_.starcraft.dialogs(visible);
  for (GameDialog& d : dialogs) {
    v.items.clear();
    bool button = false;
    for (DialogControl& c : d.controls) {
      if (!c.visible()) continue;
      const bool named = !c.text.empty();
      if (!(c.isText() && named) && !(c.isButton() && named) && !(c.isOption() && named) && !c.isList() &&
          c.type != DialogControl::Type::Edit)
        continue;
      button = button || c.isButton();
      v.items.push_back(std::move(c));
    }
    if (v.items.empty() || (inMatch && !button)) continue;
    v.address = d.address;
    v.name = d.name;
    v.rect = d.rect;
    v.screen = inMatch ? Screen::Unknown : ctx_.starcraft.screen();
    break;
  }
  if (!v.address) {
    v.items.clear();
    return v;
  }
  if (v.name == kScore) joinScores(v);
  // Texts, then lists and options, then buttons, the way out last; each in
  // reading order, the campaigns in the order of the story.
  struct Place {
    int group, row, column;
  };
  auto place = [&v](const DialogControl& c) {
    Place p{2, static_cast<int>(c.rect.top) / 10, static_cast<int>(c.rect.left)};
    if (c.isText()) p.group = v.name == kMainMenu ? 4 : 0;
    else if (!c.isButton()) p.group = 1;
    else if (c.flags & kCancelButton) p.group = 3;
    if (v.name == kRaces)
      if (const int campaign = campaignOf(v.screen, c.index)) p = {1, 0, campaign};
    return p;
  };
  std::stable_sort(v.items.begin(), v.items.end(), [&](const DialogControl& a, const DialogControl& b) {
    const Place p = place(a), q = place(b);
    if (p.group != q.group) return p.group < q.group;
    return p.row != q.row ? p.row < q.row : p.column < q.column;
  });
  return v;
}

// The score screen's table: one line for each player, each number with its
// heading, instead of loose names and numbers.
void MenuReader::joinScores(View& v) const {
  std::vector<int> joined(std::begin(kScoreColumns), std::end(kScoreColumns));
  for (int row = 0; row < kScoreRows; ++row) {
    const int name = kScoreFirstRow + row * kScoreRowStep;
    const auto player = std::find_if(v.items.begin(), v.items.end(), [name](const DialogControl& c) { return c.index == name; });
    if (player == v.items.end()) continue;
    std::string scores;
    for (int column = 0; column < 4; ++column) {
      const DialogControl *heading = v.find(kScoreColumns[column]), *number = v.find(name + 1 + column);
      if (heading && number) scores += (scores.empty() ? "" : ", ") + heading->text + " " + number->text;
      joined.push_back(name + 1 + column);
    }
    player->text += ": " + scores + ".";
  }
  v.items.erase(std::remove_if(v.items.begin(), v.items.end(), [&joined](const DialogControl& c) {
                  return std::find(joined.begin(), joined.end(), c.index) != joined.end();
                }), v.items.end());
}

// Text that isn't read out by itself: a briefing's subtitles, which are
// spoken by StarCraft's actors, the version number, and what appears next to
// a campaign when the mouse is on it.
bool MenuReader::quiet(const View& v, const DialogControl& c) {
  return (isBriefing(v.screen) && c.index == -10) || v.name == kMainMenu || v.name == kRaces;
}

void MenuReader::frame(bool inMatch, uint64_t settleMs) {
  View v = look(inMatch);
  const uint64_t now = ctx_.nowMs;
  bool changed = !v.same(pending_) || v.items.size() != pending_.items.size();
  for (size_t i = 0; !changed && i < v.items.size(); ++i) {
    const DialogControl &a = v.items[i], &b = pending_.items[i];
    // Moving: StarCraft slides its menus in.
    changed = a.address != b.address || a.text != b.text || a.checked != b.checked || a.selected != b.selected ||
              a.disabled() != b.disabled() || a.entries != b.entries || !equal(a.rect, b.rect);
  }
  if (changed) {
    if (!v.same(pending_) || now - changedMs_ >= settleMs) movingSinceMs_ = now;
    changedMs_ = now;
  }
  pending_ = v;
  // Something may never stand still; that is no reason to say nothing. The
  // score screen counts its numbers up for a few seconds.
  const uint64_t patience = settleMs + (v.name == kScore ? 8000 : 1500);
  if (now - changedMs_ < settleMs && now - movingSinceMs_ < patience) return;
  if (v.items.empty()) {
    if (!shown_.items.empty()) shown_ = View();
    return;
  }
  if (travel(v)) {
    shown_ = View();
    return;
  }
  if (v.same(shown_)) update(std::move(v));
  else show(std::move(v));
}

void MenuReader::menuFrame(bool automatic) {
  // Keep up with the player's keys and StarCraft's lists, but don't read its
  // memory on every one of its frames.
  work();
  if (ctx_.nowMs - lastLookMs_ >= 30) {
    lastLookMs_ = ctx_.nowMs;
    frame(false, automatic ? 1500 : 150);
  }
  ctx_.keys.setStarCraftKeys(wantedKeys());
}

void MenuReader::gameFrame() {
  work();
  if (ctx_.nowMs - lastLookMs_ >= 100) {
    lastLookMs_ = ctx_.nowMs;
    frame(true, 250);
  }
  ctx_.keys.setStarCraftKeys(wantedKeys());
}

void MenuReader::rest() {
  shown_ = View();
  pending_ = View();
  click_ = Click();
  acted_ = false;
  ctx_.keys.setStarCraftKeys(StarCraftKeys::None);
}

StarCraftKeys MenuReader::wantedKeys() const {
  if (shown_.items.empty()) return StarCraftKeys::None;
  const DialogControl& c = shown_.items[item_];
  const bool typing = c.type == DialogControl::Type::Edit || (c.isList() && c.entries.size() > 1);
  return typing ? StarCraftKeys::Typing : StarCraftKeys::Buttons;
}

// ---- saying it

std::string MenuReader::label(const View& v, const DialogControl& c) const {
  if (v.name == kRaces)
    if (const int campaign = campaignOf(v.screen, c.index)) return ctx_.t("CAMPAIGN_" + std::to_string(campaign));
  return flow(c.text);
}

std::string MenuReader::describe(size_t item) const {
  const DialogControl& c = shown_.items[item];
  std::string s;
  if (c.isList()) {
    s = ctx_.t("SCREEN_LIST");
    if (c.selected >= 0)
      s += ", " + flow(c.entries[static_cast<size_t>(c.selected)]) + ", " +
           ctx_.t("MENU_POSITION", {arg(c.selected + 1), arg(c.entries.size())});
    else s += ", " + ctx_.t(c.entries.empty() ? "SCREEN_LIST_EMPTY" : "SCREEN_LIST_NONE");
    return s;
  }
  if (c.type == DialogControl::Type::Edit)
    return ctx_.t("SCREEN_EDIT", {c.text.empty() ? ctx_.t("SCREEN_EDIT_EMPTY") : c.text});
  s = label(shown_, c);
  if (c.isOption()) s += ", " + ctx_.t(c.checked ? "SCREEN_CHECKED" : "SCREEN_NOT_CHECKED");
  if (c.disabled() && !c.isText()) s += ", " + ctx_.t("SCREEN_UNAVAILABLE");
  if (!s.empty() && s.back() == '.') s.pop_back();
  if (shown_.items.size() > 1)
    s += ", " + ctx_.t("MENU_POSITION", {arg(item + 1), arg(shown_.items.size())});
  return s;
}

std::string MenuReader::texts(const View& v) const {
  std::string all;
  for (const DialogControl& c : v.items)
    if (c.isText() && !quiet(v, c)) all += c.text + "\n";
  return flow(all);
}

bool MenuReader::onlyText() const {
  return std::none_of(shown_.items.begin(), shown_.items.end(), usable);
}

size_t MenuReader::firstItem(const View& v) const {
  const auto& items = v.items;
  auto first = [&items](auto&& ok) {
    return static_cast<size_t>(std::find_if(items.begin(), items.end(), ok) - items.begin());
  };
  size_t i = first([](const DialogControl& c) {
    return c.type == DialogControl::Type::Edit || (c.isList() && c.entries.size() > 1);
  });
  if (i == items.size() && v.name != kRaces)
    i = first([](const DialogControl& c) { return c.isButton() && (c.flags & kDefaultButton) && !c.disabled(); });
  if (i == items.size()) i = first([](const DialogControl& c) { return c.isButton() && !c.disabled(); });
  if (i == items.size()) i = first(usable);
  return i == items.size() ? 0 : i;
}

void MenuReader::speakScreen(bool interrupt) {
  std::string key = "screen." + shown_.name;
  if (shown_.screen == Screen::ExpansionCampaign && shown_.name == kRaces) key += ".expansion";
  std::string head = ctx_.tr.trOr(key, "");
  const std::string body = texts(shown_);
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

void MenuReader::speakItem(bool interrupt) {
  ctx_.sayText(describe(item_), interrupt);
}

void MenuReader::show(View v) {
  // A screen the player asked for replaces what is being said; one that
  // comes by itself (the briefing after the story) waits its turn.
  const bool interrupt = acted_;
  shown_ = std::move(v);
  item_ = firstItem(shown_);
  campaignPressMs_ = 0;
  speakScreen(interrupt);
  if (!explained_ && !onlyText()) {
    explained_ = true;
    ctx_.announce("SCREEN_KEYS");
  }
  acted_ = false;
}

void MenuReader::update(View v) {
  const View old = std::move(shown_);
  const uint32_t focus = old.items[item_].address;
  shown_ = std::move(v);

  if (campaignPressMs_ && ctx_.nowMs - campaignPressMs_ > 5000) {
    campaignPressMs_ = 0;
    ctx_.audio.error();
    ctx_.say("CAMPAIGN_NOT_STARTED");
  }

  // New text, such as the objectives while a briefing goes on. It is said
  // after what changed under the player's fingers.
  std::string news;
  for (const DialogControl& c : shown_.items) {
    if (!c.isText() || quiet(shown_, c)) continue;
    const DialogControl* before = old.at(c.address);
    if (!before || before->text != c.text) news += c.text + "\n";
  }
  const auto sayNews = [&] {
    if (!news.empty()) ctx_.sayText(flow(news), false);
  };

  size_t at = 0;
  while (at < shown_.items.size() && shown_.items[at].address != focus) ++at;
  if (at == shown_.items.size()) {
    item_ = firstItem(shown_);
    if (!onlyText()) speakItem(false);
    sayNews();
    return;
  }
  item_ = at;
  const DialogControl& c = shown_.items[item_];
  const DialogControl& before = *old.at(focus);
  if (c.isOption() && c.checked != before.checked) {
    ctx_.say(c.checked ? "SCREEN_CHECKED" : "SCREEN_NOT_CHECKED");
  } else if (c.isList() && c.selected != before.selected && c.selected >= 0) {
    ctx_.sayText(flow(c.entries[static_cast<size_t>(c.selected)]) + ", " +
                 ctx_.t("MENU_POSITION", {arg(c.selected + 1), arg(c.entries.size())}));
  } else if (c.type == DialogControl::Type::Edit && c.text != before.text) {
    if (c.text.size() > before.text.size() && startsWith(c.text, before.text))
      ctx_.sayText(c.text.substr(before.text.size()));
    else
      ctx_.sayText(c.text.empty() ? ctx_.t("SCREEN_EDIT_EMPTY") : c.text);
  }
  sayNews();
}

// ---- keys

void MenuReader::key(const KeyEvent& k) {
  if (k.kind != KeyEvent::Kind::Key || shown_.items.empty()) return;
  acted_ = true;
  switch (k.vk) {
    case VK_F1: ctx_.say(wantedKeys() == StarCraftKeys::Typing ? "SCREEN_HELP_TYPING" : "SCREEN_HELP"); return;
    case VK_F2: speakScreen(true); return;
    case VK_DOWN: move(1, false); return;
    case VK_UP: move(-1, false); return;
    case VK_TAB: move(k.shift ? -1 : 1, true); return;
    case VK_HOME: case VK_END:
      item_ = k.vk == VK_HOME ? 0 : shown_.items.size() - 1;
      ctx_.audio.menuMove();
      speakItem();
      return;
    case VK_RETURN: case VK_SPACE:
      if (!k.repeat) activate();
      return;
    default: return;
  }
}

void MenuReader::move(int dir, bool usableOnly) {
  const size_t n = shown_.items.size(), before = item_;
  size_t at = item_;
  for (size_t tries = 0; tries < n; ++tries) {
    at = (at + (dir > 0 ? 1 : n - 1)) % n;
    if (!usableOnly || usable(shown_.items[at])) break;
  }
  const bool wrapped = dir > 0 ? at <= before : at >= before;
  item_ = at;
  if (wrapped) ctx_.audio.menuWrap();
  else ctx_.audio.menuMove();
  speakItem();
}

void MenuReader::activate() {
  if (onlyText()) {  // the story: a click turns the page
    click(static_cast<int>(shown_.rect.left + shown_.rect.right) / 2,
          static_cast<int>(shown_.rect.top + shown_.rect.bottom) / 2);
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
  if (c.isList()) {  // Enter in a list with one entry: go on with it
    for (const DialogControl& b : shown_.items)
      if (b.isButton() && (b.flags & kDefaultButton) && !b.disabled()) {
        press(b);
        return;
      }
    ctx_.audio.error();
    return;
  }
  press(c);
}

void MenuReader::press(const DialogControl& c) {
  ctx_.audio.select();
  if (shown_.name == kRaces && campaignOf(shown_.screen, c.index)) campaignPressMs_ = ctx_.nowMs;
  click(static_cast<int>(c.hot.left + c.hot.right) / 2, static_cast<int>(c.hot.top + c.hot.bottom) / 2);
}

void MenuReader::click(int x, int y) {
  if (click_.step) return;  // one at a time
  click_ = {x, y, 1, 0};
}

void MenuReader::work() {
  if (!click_.step || ctx_.nowMs < click_.atMs) return;
  const HWND window = findStarCraftWindow();
  RECT client{};
  if (!window || !GetClientRect(window, &client) || client.right <= 0 || client.bottom <= 0) {
    click_ = Click();
    return;
  }
  // StarCraft draws 640x480, stretched when BWAPI's window mode makes it so.
  const LPARAM at = MAKELPARAM(click_.x * client.right / 640, click_.y * client.bottom / 480);
  switch (click_.step) {
    case 1: PostMessageW(window, WM_MOUSEMOVE, 0, at); break;
    case 2: PostMessageW(window, WM_LBUTTONDOWN, MK_LBUTTON, at); break;
    default:
      PostMessageW(window, WM_LBUTTONUP, 0, at);
      click_ = Click();
      return;
  }
  ++click_.step;
  click_.atMs = ctx_.nowMs + kClickStepMs;
}

// ---- straight to a campaign

void MenuReader::startCampaign(int number) {
  campaign_ = number >= 1 && number <= kCampaigns ? number : 0;
  travelStep_ = 0;
  travelPressMs_ = 0;
}

// Returns true if the screen is only passed through and needn't be read.
bool MenuReader::travel(const View& v) {
  if (!campaign_) return false;
  const bool original = campaign_ <= 3;
  int step = 0, button = 0;
  if (v.name == kMainMenu) {
    step = 1;
    button = kMainSinglePlayer;
  } else if (v.name == kGameType && v.find(kTypeOriginal) && v.find(kTypeExpansion)) {
    step = 2;
    button = original ? kTypeOriginal : kTypeExpansion;
  } else if (v.name == kLogin) {
    // With one player name there is nothing to choose.
    step = 3;
    const auto list = std::find_if(v.items.begin(), v.items.end(), [](const DialogControl& c) { return c.isList(); });
    if (list != v.items.end() && list->entries.size() == 1) button = kLoginOk;
  } else if (v.name == kRaces) {
    step = 4;
    if ((v.screen == Screen::ExpansionCampaign) != original) button = campaignButton(campaign_);
  } else {
    return false;  // a question for the player; go on afterwards
  }
  if (step < travelStep_) {  // the player went back: they want something else
    campaign_ = 0;
    return false;
  }
  if (step > travelStep_) travelPressMs_ = 0;
  travelStep_ = step;
  const DialogControl* c = button ? v.find(button) : nullptr;
  if (!c) {
    if (step != 3) campaign_ = 0;  // not the screen it should be
    return false;
  }
  if (click_.step) return true;
  if (travelPressMs_ == 0) {
    travelPressMs_ = ctx_.nowMs;
  } else if (ctx_.nowMs - travelPressMs_ < 4000) {
    return true;  // give it time
  } else {
    campaign_ = 0;  // it won't go further: let the player see where they are
    return false;
  }
  click(static_cast<int>(c->hot.left + c->hot.right) / 2, static_cast<int>(c->hot.top + c->hot.bottom) / 2);
  return true;
}

} // namespace bc
