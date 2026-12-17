// SPDX-License-Identifier: MIT
#include "CmdLine.h"

namespace bc {

std::u16string quoteArg(const std::u16string& arg) {
  // Rules from "Everyone quotes command line arguments the wrong way"
  // (D. Colascione): backslashes are literal unless they precede a quote.
  std::u16string out = u"\"";
  size_t backslashes = 0;
  for (char16_t c : arg) {
    if (c == u'\\') {
      ++backslashes;
      continue;
    }
    if (c == u'"') {
      out.append(backslashes * 2 + 1, u'\\');
      out.push_back(u'"');
    } else {
      out.append(backslashes, u'\\');
      // Newlines and NULs would end or confuse the command line.
      out.push_back((c == u'\n' || c == u'\r' || c == 0) ? u' ' : c);
    }
    backslashes = 0;
  }
  out.append(backslashes * 2, u'\\');
  out.push_back(u'"');
  return out;
}

std::u16string buildCommandLine(const std::vector<std::u16string>& argv) {
  std::u16string out;
  for (size_t i = 0; i < argv.size(); ++i) {
    if (i) out.push_back(u' ');
    out += quoteArg(argv[i]);
  }
  return out;
}

} // namespace bc
