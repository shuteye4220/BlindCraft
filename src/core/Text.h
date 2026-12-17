// BlindCraft - portable text helpers (UTF-8 <-> UTF-16, trimming, formatting).
// SPDX-License-Identifier: MIT
#pragma once

#include <filesystem>
#include <string>
#include <type_traits>
#include <vector>

namespace bc {

// Converts UTF-8 to UTF-16. Invalid sequences become U+FFFD.
std::u16string utf8ToUtf16(const std::string& in);
// Converts UTF-16 to UTF-8. Unpaired surrogates become U+FFFD.
std::string utf16ToUtf8(const std::u16string& in);

// All paths inside BlindCraft are UTF-8 strings; this turns one into a
// filesystem path without going through the ANSI code page on Windows.
std::filesystem::path pathFromUtf8(const std::string& utf8);
std::string pathToUtf8(const std::filesystem::path& p);

std::string trim(const std::string& s);
std::string toLower(std::string s);
bool startsWith(const std::string& s, const std::string& prefix);

// Replaces {0}, {1}, ... with the matching argument. "{{" yields "{".
// Placeholders with no matching argument are left as they are.
std::string formatTemplate(const std::string& tmpl, const std::vector<std::string>& args);

// Lets callers pass ints and strings alike to formatTemplate().
inline std::string arg(const std::string& s) { return s; }
inline std::string arg(const char* s) { return s ? std::string(s) : std::string(); }
template <class T, std::enable_if_t<std::is_integral_v<T>, int> = 0>
std::string arg(T v) { return std::to_string(v); }

// Makes text safe to hand to a speech engine or print: drops control
// characters, collapses whitespace runs and caps the length. Chat messages
// from other players pass through here, so this must never throw.
std::string sanitizeForSpeech(const std::string& s, size_t maxLen = 500);

} // namespace bc
