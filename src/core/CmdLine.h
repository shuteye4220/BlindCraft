// BlindCraft - Windows command-line quoting.
// SPDX-License-Identifier: MIT
#pragma once

#include <string>
#include <vector>

namespace bc {

// Quotes one argument so CommandLineToArgvW / the MSVC runtime (and Wine,
// when it starts a Unix program) parse it back to exactly `arg`.
// Text from other players ends up here, so no shell is ever involved and
// every argument is quoted.
std::u16string quoteArg(const std::u16string& arg);
std::u16string buildCommandLine(const std::vector<std::u16string>& argv);

} // namespace bc
