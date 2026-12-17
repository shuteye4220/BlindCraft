// SPDX-License-Identifier: MIT
#include "Config.h"

#include <cstdlib>
#include <fstream>
#include <sstream>
#include <system_error>

#include "Text.h"

namespace bc {

namespace {
constexpr std::streamsize kMaxConfigBytes = 256 * 1024;
}

void Config::parse(const std::string& textIn) {
  std::string text = textIn;
  if (startsWith(text, "\xEF\xBB\xBF")) text.erase(0, 3);
  std::istringstream in(text);
  std::string line;
  while (std::getline(in, line)) {
    std::string t = trim(line);
    if (t.empty() || t[0] == '#' || t[0] == ';' || t[0] == '[') continue;
    size_t eq = t.find('=');
    if (eq == std::string::npos || eq == 0) continue;
    std::string key = toLower(trim(t.substr(0, eq)));
    if (key.empty()) continue;
    values_[key] = trim(t.substr(eq + 1));
  }
}

bool Config::load(const std::string& path) {
  std::ifstream f(pathFromUtf8(path), std::ios::binary);
  if (!f) return false;
  f.seekg(0, std::ios::end);
  std::streamsize size = f.tellg();
  if (size < 0 || size > kMaxConfigBytes) return false;
  f.seekg(0, std::ios::beg);
  std::string data(static_cast<size_t>(size), '\0');
  if (size > 0 && !f.read(&data[0], size)) return false;
  parse(data);
  return true;
}

std::string Config::serialize() const {
  std::ostringstream out;
  out << "# BlindCraft settings. Edit while the game is closed, or change\n"
         "# them in-game (F12 speech, Ctrl+L language). See docs/SETTINGS.md.\n";
  for (const auto& kv : values_) out << kv.first << " = " << kv.second << "\n";
  return out.str();
}

bool Config::save(const std::string& path) const {
  const auto target = pathFromUtf8(path);
  auto tmp = target;
  tmp += ".tmp";
  {
    std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    const std::string data = serialize();
    f.write(data.data(), static_cast<std::streamsize>(data.size()));
    if (!f) return false;
  }
  std::error_code ec;
  std::filesystem::rename(tmp, target, ec);
  if (ec) {
    std::filesystem::remove(tmp, ec);
    return false;
  }
  return true;
}

std::string Config::getString(const std::string& key, const std::string& def) const {
  auto it = values_.find(toLower(key));
  return it == values_.end() ? def : it->second;
}

int Config::getInt(const std::string& key, int def, int minValue, int maxValue) const {
  auto it = values_.find(toLower(key));
  if (it == values_.end() || it->second.empty()) return def;
  char* end = nullptr;
  long v = std::strtol(it->second.c_str(), &end, 10);
  if (end == it->second.c_str()) return def;
  if (v < minValue) return minValue;
  if (v > maxValue) return maxValue;
  return static_cast<int>(v);
}

float Config::getFloat(const std::string& key, float def, float minValue, float maxValue) const {
  auto it = values_.find(toLower(key));
  if (it == values_.end() || it->second.empty()) return def;
  char* end = nullptr;
  float v = std::strtof(it->second.c_str(), &end);
  if (end == it->second.c_str() || v != v) return def;  // v != v: NaN
  if (v < minValue) return minValue;
  if (v > maxValue) return maxValue;
  return v;
}

bool Config::getBool(const std::string& key, bool def) const {
  auto it = values_.find(toLower(key));
  if (it == values_.end()) return def;
  std::string v = toLower(it->second);
  if (v == "1" || v == "true" || v == "yes" || v == "on") return true;
  if (v == "0" || v == "false" || v == "no" || v == "off") return false;
  return def;
}

void Config::set(const std::string& key, const std::string& value) {
  // Values are single-line by construction.
  std::string v;
  for (char c : value) v.push_back(c == '\n' || c == '\r' ? ' ' : c);
  values_[toLower(trim(key))] = trim(v);
}

} // namespace bc
