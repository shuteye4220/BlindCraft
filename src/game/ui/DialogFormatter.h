// BlindCraft - screen-specific native dialog building and spoken formatting.
// SPDX-License-Identifier: MIT
//
// Isolates StarCraft 1.16.1 screen-specific rules (End score table merging,
// MainMenu/Races ordering, quiet briefing subtitles, initial focus heuristics,
// and screen/campaign titles) so MenuReader remains a thin orchestrator.
#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "../../core/MenuLayout.h"
#include "../../platform/Dialogs.h"
#include "../Context.h"
#include "ComboControl.h"
#include "MenuView.h"

namespace bc::uiControls::DialogFormatter {

// Selects the front readable dialog and sorts its visible controls into spoken
// reading order (merging score table columns on End and ordering campaigns by
// episode on RaceSelection).
MenuView buildView(const std::vector<GameDialog>& dialogs, bool inMatch, Screen screen);

// True for decorative/redundant static text that should not be spoken
// automatically on screen entry or updates (briefing subtitles, MainMenu/Races).
bool isQuietText(const MenuView& v, const DialogControl& c);

// Joins all non-quiet static texts in `v` into one natural spoken string.
std::string spokenTexts(const MenuView& v);

// Picks the most helpful initial focus item when a screen first appears.
size_t initialFocus(const MenuView& v);

// Resolves the localized screen heading for `v` (including expansion Races).
std::string screenTitle(const Context& ctx, const MenuView& v);

// Resolves the spoken label for a non-list/non-edit control (campaign episode
// names on RaceSelection, contextual labels for combos, or flowed native text).
std::string controlLabel(const Context& ctx, const MenuView& v, const DialogControl& c,
                         const ComboControl& combo);

}  // namespace bc::uiControls::DialogFormatter
