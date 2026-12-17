// BlindCraft - editing Windows-style .ini text (bwapi.ini).
// SPDX-License-Identifier: MIT
#pragma once

#include <string>
#include <utility>
#include <vector>

namespace bc {

using IniValues = std::vector<std::pair<std::string, std::string>>;

// Returns `ini` with each key of `values` set in [section]. Existing keys
// keep their place (and any comment after the value is dropped); new keys
// go at the end of the section; a missing section is appended. Section and
// key names match case-insensitively. Everything else (other sections,
// comments, line endings) is left as it was.
std::string iniSet(const std::string& ini, const std::string& section, const IniValues& values);

// Value of key in [section], or `def`. For tests and checks.
std::string iniGet(const std::string& ini, const std::string& section, const std::string& key,
                   const std::string& def = {});

} // namespace bc
