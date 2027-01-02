// SPDX-License-Identifier: MIT
#include "DialogFormatter.h"

#include <algorithm>

#include "EditControl.h"
#include "ListControl.h"

namespace bc::uiControls::DialogFormatter {

namespace {

// Merges StarCraft's End score screen columns into one spoken summary per player
// row and drops the separate heading/number cells.
void joinScores(MenuView& v) {
  std::vector<int> joined(std::begin(MenuLayout::kScoreColumns), std::end(MenuLayout::kScoreColumns));
  for (int row = 0; row < MenuLayout::kScoreRows; ++row) {
    const int name = MenuLayout::kScoreFirstRow + row * MenuLayout::kScoreRowStep;
    const auto player = std::find_if(v.items.begin(), v.items.end(),
                                     [name](const DialogControl& c) { return c.index == name; });
    if (player == v.items.end()) continue;
    std::string scores;
    for (int column = 0; column < 4; ++column) {
      const DialogControl* heading = v.find(MenuLayout::kScoreColumns[column]);
      const DialogControl* number = v.find(name + 1 + column);
      if (heading && number) scores += (scores.empty() ? "" : ", ") + heading->text + " " + number->text;
      joined.push_back(name + 1 + column);
    }
    player->text += ": " + scores + ".";
  }
  v.items.erase(std::remove_if(v.items.begin(), v.items.end(), [&joined](const DialogControl& c) {
                  return std::find(joined.begin(), joined.end(), c.index) != joined.end();
                }),
                v.items.end());
}

}  // namespace

MenuView buildView(const std::vector<GameDialog>& dialogs, bool inMatch, Screen screen) {
  MenuView v;
  for (const GameDialog& d : dialogs) {
    v.items.clear();
    bool button = false;
    for (const DialogControl& c : d.controls) {
      if (!c.visible()) continue;
      const bool named = !c.text.empty();
      if (!(c.isText() && named) && !(c.isButton() && named) && !(c.isOption() && named) && !c.hasEntries() &&
          c.type != DialogControl::Type::Edit)
        continue;
      button = button || c.isButton();
      v.items.push_back(c);
    }
    if (v.items.empty() || (inMatch && !button)) continue;
    v.address = d.address;
    v.name = d.name;
    v.bounds = d.layoutRect();
    v.screen = screen;
    break;
  }
  if (!v.address) {
    v.items.clear();
    return v;
  }
  if (v.name == MenuLayout::kScore) joinScores(v);

  // Texts, then lists/combos/options, then buttons, Cancel last; each in
  // reading order, with campaigns ordered by episode.
  struct Place {
    int group, row, column;
  };
  auto place = [&v](const DialogControl& c) {
    const auto rect = c.layoutRect();
    Place p{2, rect.top / 10, rect.left};
    if (c.isText()) p.group = v.name == MenuLayout::kMainMenu ? 4 : 0;
    else if (!c.isButton()) p.group = 1;
    else if (c.flags & MenuLayout::kFlagCancelButton) p.group = 3;
    if (v.name == MenuLayout::kRaces) {
      if (const int campaign = MenuLayout::campaignOf(v.screen, c.index)) p = {1, 0, campaign};
    }
    return p;
  };
  std::stable_sort(v.items.begin(), v.items.end(), [&](const DialogControl& a, const DialogControl& b) {
    const Place p = place(a), q = place(b);
    if (p.group != q.group) return p.group < q.group;
    return p.row != q.row ? p.row < q.row : p.column < q.column;
  });
  return v;
}

bool isQuietText(const MenuView& v, const DialogControl& c) {
  return (MenuLayout::isBriefingScreen(v.screen) && c.index == MenuLayout::kBriefingSubtitleIndex) ||
         v.name == MenuLayout::kMainMenu || v.name == MenuLayout::kRaces;
}

std::string spokenTexts(const MenuView& v) {
  std::string all;
  for (const DialogControl& c : v.items)
    if (c.isText() && !isQuietText(v, c)) all += c.text + "\n";
  return flowText(all);
}

size_t initialFocus(const MenuView& v) {
  const auto& items = v.items;
  auto first = [&items](auto&& ok) {
    return static_cast<size_t>(std::find_if(items.begin(), items.end(), ok) - items.begin());
  };
  if (MenuLayout::isCreateScreen(v.screen, v.name)) {
    const auto map = first([](const DialogControl& c) { return c.isListBox() && !c.disabled(); });
    if (map != items.size()) return map;
  }
  size_t i = first([&v](const DialogControl& c) {
    return EditControl::isEditableField(c) || ListControl::usesNativeListKeys(c, v.name);
  });
  if (i == items.size() && v.name != MenuLayout::kRaces) {
    i = first([](const DialogControl& c) {
      return c.isButton() && (c.flags & MenuLayout::kFlagDefaultButton) && !c.disabled();
    });
  }
  if (i == items.size()) i = first([](const DialogControl& c) { return c.isButton() && !c.disabled(); });
  if (i == items.size()) i = first(MenuView::usable);
  return i == items.size() ? 0 : i;
}

std::string screenTitle(const Context& ctx, const MenuView& v) {
  std::string key = "screen." + v.name;
  if (v.screen == Screen::ExpansionCampaign && v.name == MenuLayout::kRaces) key += ".expansion";
  return ctx.tr.trOr(key, "");
}

std::string controlLabel(const Context& ctx, const MenuView& v, const DialogControl& c,
                         const ComboControl& combo) {
  if (v.name == MenuLayout::kRaces) {
    if (const int campaign = MenuLayout::campaignOf(v.screen, c.index))
      return ctx.t("CAMPAIGN_" + std::to_string(campaign));
  }
  if (c.isCombo()) return combo.label(ctx, v, c);
  return flowText(c.text);
}

}  // namespace bc::uiControls::DialogFormatter
