// BlindCraft - translation tables.
// SPDX-License-Identifier: MIT
//
// File format (UTF-8, one entry per line):
//   # comment
//   KEY=Text with {0} placeholders
// Lookups fall back to the fallback table (English), then to the key itself,
// and every miss is recorded so translators can be given a list.
#pragma once

#include <map>
#include <set>
#include <string>
#include <vector>

namespace bc {

class LangTable {
 public:
  // Parses lang-file text. Returns the number of entries read.
  size_t parse(const std::string& text);
  bool loadFile(const std::string& path);

  bool has(const std::string& key) const { return entries_.count(key) != 0; }
  const std::string* find(const std::string& key) const;
  size_t size() const { return entries_.size(); }
  const std::map<std::string, std::string>& entries() const { return entries_; }

  std::string name;  // value of the LANGUAGE_NAME key, or the file stem

 private:
  std::map<std::string, std::string> entries_;
};

class Translator {
 public:
  void setPrimary(LangTable t) { primary_ = std::move(t); }
  void setFallback(LangTable t) { fallback_ = std::move(t); }
  const LangTable& primary() const { return primary_; }

  // Text for key, formatted with args. Never empty for a non-empty key.
  std::string tr(const std::string& key, const std::vector<std::string>& args = {}) const;
  // Like tr(), but returns `defaultText` (formatted) and records nothing when
  // the key is missing everywhere. Used for unit names that have a built-in
  // English fallback.
  std::string trOr(const std::string& key, const std::string& defaultText,
                   const std::vector<std::string>& args = {}) const;

  const std::set<std::string>& missing() const { return missing_; }
  // Builds a lang file listing every key the primary table lacks but the
  // fallback has, with the fallback text, ready for a translator.
  std::string missingReport() const;

 private:
  LangTable primary_;
  LangTable fallback_;
  mutable std::set<std::string> missing_;
};

} // namespace bc
