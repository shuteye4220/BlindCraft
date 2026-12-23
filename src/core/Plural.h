// BlindCraft - which plural form a language uses for a count.
// SPDX-License-Identifier: MIT
#pragma once

#include <string>

namespace bc {

enum class PluralForm { One, Few, Many };

// `rule` is a language file's PLURAL_RULE:
//   "en"          English (BlindCraft adds the -s itself)
//   "" / "other"  singular for 1, plural.<Type> otherwise (Spanish, French...)
//   "fr"          like "", but 0 counts as singular too
//   "pl"          Polish: 1; 2-4, 22-24... (not 12-14); everything else
//   "ru"          Russian, Ukrainian: 1, 21, 31... (not 11); 2-4, 22-24... (not 12-14); the rest
//   "none"        no plurals: Chinese, Japanese, Korean
PluralForm pluralForm(const std::string& rule, int n);

} // namespace bc
