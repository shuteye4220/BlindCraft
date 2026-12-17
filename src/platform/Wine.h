// BlindCraft - detecting Wine and reaching the Linux side from it.
// SPDX-License-Identifier: MIT
#pragma once

#include <string>

namespace bc {

// True when running under Wine (ntdll exports wine_get_version).
bool isWine();
std::string wineVersion();

// Windows path (e.g. Z:\usr\bin\spd-say) for a Unix path, or "" if not
// under Wine or the file can't be mapped.
std::string wineDosPath(const std::string& unixPath);

} // namespace bc
