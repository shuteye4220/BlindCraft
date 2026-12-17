// SPDX-License-Identifier: MIT
#include "IniFile.h"

#include <sstream>

#include "Text.h"

namespace bc {

namespace {
std::vector<std::string> splitLines(const std::string& s, bool& crlf) {
  crlf = s.find("\r\n") != std::string::npos;
  std::vector<std::string> out;
  std::string cur;
  for (char c : s) {
    if (c == '\n') {
      if (!cur.empty() && cur.back() == '\r') cur.pop_back();
      out.push_back(cur);
      cur.clear();
    } else {
      cur.push_back(c);
    }
  }
  if (!cur.empty()) out.push_back(cur);
  return out;
}

// "[name]" -> "name" (lower case), or "" if the line isn't a header.
std::string headerOf(const std::string& line) {
  const std::string t = trim(line);
  if (t.size() < 2 || t.front() != '[') return {};
  const size_t close = t.find(']');
  if (close == std::string::npos) return {};
  return toLower(trim(t.substr(1, close - 1)));
}

// Key of a "key = value" line (lower case), or "" for comments and blanks.
std::string keyOf(const std::string& line) {
  const std::string t = trim(line);
  if (t.empty() || t[0] == ';' || t[0] == '#' || t[0] == '[') return {};
  const size_t eq = t.find('=');
  if (eq == std::string::npos) return {};
  return toLower(trim(t.substr(0, eq)));
}
}  // namespace

std::string iniSet(const std::string& ini, const std::string& section, const IniValues& values) {
  bool crlf = false;
  std::vector<std::string> lines = splitLines(ini, crlf);
  const std::string want = toLower(section);
  std::vector<bool> done(values.size(), false);

  // Find the section's range [start, end).
  size_t start = lines.size(), end = lines.size();
  for (size_t i = 0; i < lines.size(); ++i) {
    const std::string h = headerOf(lines[i]);
    if (h.empty()) continue;
    if (start == lines.size() && h == want) {
      start = i + 1;
    } else if (start != lines.size()) {
      end = i;
      break;
    }
  }
  if (start == lines.size()) {
    if (!lines.empty() && !trim(lines.back()).empty()) lines.push_back("");
    lines.push_back("[" + section + "]");
    start = end = lines.size();
  }
  // Replace keys already there.
  for (size_t i = start; i < end; ++i) {
    const std::string k = keyOf(lines[i]);
    if (k.empty()) continue;
    for (size_t v = 0; v < values.size(); ++v) {
      if (toLower(values[v].first) != k) continue;
      const std::string& raw = lines[i];
      const std::string keyText = trim(raw.substr(0, raw.find('=')));
      lines[i] = keyText + " = " + values[v].second;
      done[v] = true;
    }
  }
  // Add the rest after the section's last non-blank line.
  size_t insertAt = end;
  while (insertAt > start && trim(lines[insertAt - 1]).empty()) --insertAt;
  std::vector<std::string> added;
  for (size_t v = 0; v < values.size(); ++v)
    if (!done[v]) added.push_back(values[v].first + " = " + values[v].second);
  lines.insert(lines.begin() + static_cast<std::ptrdiff_t>(insertAt), added.begin(), added.end());

  std::string out;
  const char* nl = crlf ? "\r\n" : "\n";
  for (const auto& l : lines) {
    out += l;
    out += nl;
  }
  return out;
}

std::string iniGet(const std::string& ini, const std::string& section, const std::string& key,
                   const std::string& def) {
  bool crlf = false;
  const std::string want = toLower(section), wantKey = toLower(key);
  bool in = false;
  for (const auto& line : splitLines(ini, crlf)) {
    const std::string h = headerOf(line);
    if (!h.empty()) {
      in = h == want;
      continue;
    }
    if (in && keyOf(line) == wantKey) return trim(line.substr(line.find('=') + 1));
  }
  return def;
}

} // namespace bc
