// SPDX-License-Identifier: MIT
#include "Lang.h"

#include <fstream>
#include <sstream>

#include "Text.h"

namespace bc {

namespace {
// Lang files are small; refuse anything absurd so a bad file can't eat memory.
constexpr std::streamsize kMaxLangFileBytes = 4 * 1024 * 1024;

std::string unescape(const std::string& v) {
  std::string out;
  out.reserve(v.size());
  for (size_t i = 0; i < v.size(); ++i) {
    if (v[i] == '\\' && i + 1 < v.size()) {
      char n = v[i + 1];
      if (n == 'n') { out.push_back('\n'); ++i; continue; }
      if (n == '\\') { out.push_back('\\'); ++i; continue; }
    }
    out.push_back(v[i]);
  }
  return out;
}
}  // namespace

size_t LangTable::parse(const std::string& textIn) {
  std::string text = textIn;
  if (startsWith(text, "\xEF\xBB\xBF")) text.erase(0, 3);  // UTF-8 BOM
  std::istringstream in(text);
  std::string line;
  size_t count = 0;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    std::string t = trim(line);
    if (t.empty() || t[0] == '#' || t[0] == ';') continue;
    size_t eq = t.find('=');
    if (eq == std::string::npos || eq == 0) continue;
    std::string key = trim(t.substr(0, eq));
    std::string value = unescape(trim(t.substr(eq + 1)));
    if (key.empty()) continue;
    entries_[key] = value;
    ++count;
  }
  auto it = entries_.find("LANGUAGE_NAME");
  if (it != entries_.end()) name = it->second;
  return count;
}

bool LangTable::loadFile(const std::string& path) {
  std::ifstream f(pathFromUtf8(path), std::ios::binary);
  if (!f) return false;
  f.seekg(0, std::ios::end);
  std::streamsize size = f.tellg();
  if (size < 0 || size > kMaxLangFileBytes) return false;
  f.seekg(0, std::ios::beg);
  std::string data(static_cast<size_t>(size), '\0');
  if (size > 0 && !f.read(&data[0], size)) return false;
  parse(data);
  return true;
}

const std::string* LangTable::find(const std::string& key) const {
  auto it = entries_.find(key);
  return it == entries_.end() ? nullptr : &it->second;
}

std::string Translator::tr(const std::string& key, const std::vector<std::string>& args) const {
  if (const std::string* v = primary_.find(key)) return formatTemplate(*v, args);
  missing_.insert(key);
  if (const std::string* v = fallback_.find(key)) return formatTemplate(*v, args);
  // Last resort: speak the key in a readable way, with the arguments.
  std::string out = key;
  for (auto& c : out)
    if (c == '_' || c == '.') c = ' ';
  for (const auto& a : args) out += ", " + a;
  return out;
}

std::string Translator::trOr(const std::string& key, const std::string& defaultText,
                             const std::vector<std::string>& args) const {
  if (const std::string* v = primary_.find(key)) return formatTemplate(*v, args);
  if (const std::string* v = fallback_.find(key)) {
    missing_.insert(key);
    return formatTemplate(*v, args);
  }
  return formatTemplate(defaultText, args);
}

std::string Translator::missingReport() const {
  std::ostringstream out;
  out << "# Keys missing from " << (primary_.name.empty() ? "this language" : primary_.name)
      << ".\n# Translate the text after '=' and paste the lines into your .lang file.\n";
  for (const auto& kv : fallback_.entries()) {
    if (primary_.has(kv.first)) continue;
    std::string v = kv.second;
    std::string esc;
    for (char c : v) {
      if (c == '\n') esc += "\\n";
      else if (c == '\\') esc += "\\\\";
      else esc.push_back(c);
    }
    out << kv.first << "=" << esc << "\n";
  }
  return out.str();
}

} // namespace bc
