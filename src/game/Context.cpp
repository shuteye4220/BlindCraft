// SPDX-License-Identifier: MIT
#include "Context.h"

#include <algorithm>
#include <filesystem>
#include <system_error>

namespace bc {

namespace {
// Language codes become file names, so only allow plain codes like "en",
// "pt-BR" or "zh_CN" (no slashes, dots or drive letters).
bool validCode(const std::string& c) {
  if (c.empty() || c.size() > 16) return false;
  for (char ch : c) {
    const bool ok = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') ||
                    ch == '-' || ch == '_';
    if (!ok) return false;
  }
  return true;
}
}  // namespace

bool Context::loadLanguage(const std::string& code) {
  if (!validCode(code)) return false;
  LangTable en;
  en.loadFile(langDir + "/en.lang");
  if (code == "en") {
    tr.setFallback(en);
    tr.setPrimary(en);
    langCode = code;
    return true;
  }
  LangTable primary;
  if (!primary.loadFile(langDir + "/" + code + ".lang")) return false;
  if (primary.name.empty()) primary.name = code;
  tr.setFallback(std::move(en));
  tr.setPrimary(std::move(primary));
  langCode = code;
  return true;
}

std::vector<std::string> Context::availableLanguages() const {
  std::vector<std::string> out;
  std::error_code ec;
  for (const auto& entry : std::filesystem::directory_iterator(pathFromUtf8(langDir), ec)) {
    if (!entry.is_regular_file(ec)) continue;
    const auto& p = entry.path();
    if (p.extension() != ".lang") continue;
    std::string stem = pathToUtf8(p.stem());
    if (validCode(stem)) out.push_back(stem);
  }
  std::sort(out.begin(), out.end());
  return out;
}

} // namespace bc
