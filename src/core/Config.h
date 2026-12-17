// BlindCraft - settings file (blindcraft.ini).
// SPDX-License-Identifier: MIT
#pragma once

#include <map>
#include <string>

namespace bc {

// A flat key=value settings file. Unknown keys are kept, so a newer build's
// settings survive an older one. Lines starting with # or ; are comments and
// '[section]' headers are ignored (the file is flat on purpose).
class Config {
 public:
  void parse(const std::string& text);
  bool load(const std::string& path);
  // Writes atomically (temp file + rename) so a crash can't truncate it.
  bool save(const std::string& path) const;
  std::string serialize() const;

  std::string getString(const std::string& key, const std::string& def = {}) const;
  int getInt(const std::string& key, int def, int minValue, int maxValue) const;
  bool getBool(const std::string& key, bool def) const;
  float getFloat(const std::string& key, float def, float minValue, float maxValue) const;

  void set(const std::string& key, const std::string& value);
  void setInt(const std::string& key, int v) { set(key, std::to_string(v)); }
  void setBool(const std::string& key, bool v) { set(key, v ? "1" : "0"); }

 private:
  std::map<std::string, std::string> values_;
};

} // namespace bc
