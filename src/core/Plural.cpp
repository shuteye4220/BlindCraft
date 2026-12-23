// SPDX-License-Identifier: MIT
#include "Plural.h"

#include <cstdlib>

namespace bc {

PluralForm pluralForm(const std::string& rule, int n) {
  const int a = std::abs(n), last = a % 10, lastTwo = a % 100;
  const bool fewDigits = last >= 2 && last <= 4 && !(lastTwo >= 12 && lastTwo <= 14);
  if (rule == "none") return PluralForm::One;
  if (rule == "pl") return a == 1 ? PluralForm::One : fewDigits ? PluralForm::Few : PluralForm::Many;
  if (rule == "ru") return (last == 1 && lastTwo != 11) ? PluralForm::One : fewDigits ? PluralForm::Few : PluralForm::Many;
  if (rule == "fr") return a <= 1 ? PluralForm::One : PluralForm::Many;
  return a == 1 ? PluralForm::One : PluralForm::Many;
}

} // namespace bc
