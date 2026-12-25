// SPDX-License-Identifier: MIT
#include "Journal.h"

#include <cstdio>

namespace bc {

namespace {

// One line each: newlines become " / ", and very long text is cut.
std::string oneLine(const std::string& s) {
  std::string out;
  out.reserve(s.size() < 600 ? s.size() : 600);
  for (char c : s) {
    if (out.size() >= 600) {
      out += "...";
      break;
    }
    if (c == '\r') continue;
    if (c == '\n') out += " / ";
    else out += c;
  }
  return out;
}

}  // namespace

void Journal::add(uint64_t ms, const std::string& when, const std::string& kind, const std::string& text) {
  if (max_ == 0) return;
  std::string line = oneLine(text);
  if (!entries_.empty()) {
    Entry& last = entries_.back();
    if (last.kind == kind && last.text == line && ms >= last.ms && ms - last.ms < 2000) {
      ++last.repeats;
      last.ms = ms;
      return;
    }
  }
  entries_.push_back({ms, when, kind, std::move(line)});
  while (entries_.size() > max_) entries_.pop_front();
}

std::string Journal::text(uint64_t nowMs, uint64_t windowMs) const {
  std::string out;
  for (const Entry& e : entries_) {
    if (nowMs > e.ms && nowMs - e.ms > windowMs) continue;
    const uint64_t ago = nowMs > e.ms ? nowMs - e.ms : 0;
    char age[32];
    std::snprintf(age, sizeof age, "-%llu.%llus", static_cast<unsigned long long>(ago / 1000),
                  static_cast<unsigned long long>((ago % 1000) / 100));
    out += e.when;
    out += " [";
    out += age;
    out += "] ";
    out += e.kind;
    out += ": ";
    out += e.text;
    if (e.repeats > 1) out += " (x" + std::to_string(e.repeats) + ")";
    out += '\n';
  }
  return out;
}

} // namespace bc
