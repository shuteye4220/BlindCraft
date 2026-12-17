// BlindCraft - groups bursts of similar events into one announcement.
// SPDX-License-Identifier: MIT
//
// "Marine ready", "Marine ready", "Marine ready" within a second becomes
// "3 Marines ready". Each category (e.g. "ready", "lost", "spotted") has its
// own window; a batch is released `windowMs` after its first event.
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace bc {

struct BatchItem {
  std::string name;  // already translated display name
  int count = 0;
};

struct Batch {
  std::string category;
  std::vector<BatchItem> items;  // in order of first appearance
  int x = 0, y = 0;              // location of the first event (tiles)
  bool hasLocation = false;
  int total() const;
};

class EventBatcher {
 public:
  explicit EventBatcher(uint32_t windowMs = 1200) : windowMs_(windowMs) {}

  void add(uint64_t nowMs, const std::string& category, const std::string& name);
  void add(uint64_t nowMs, const std::string& category, const std::string& name, int x, int y);

  // Returns batches whose window has elapsed, oldest first.
  std::vector<Batch> take(uint64_t nowMs);
  // Returns everything pending regardless of time (e.g. at game end).
  std::vector<Batch> takeAll();
  bool empty() const { return pending_.empty(); }

 private:
  struct Pending {
    uint64_t firstMs = 0;
    Batch batch;
  };
  void addImpl(uint64_t nowMs, const std::string& category, const std::string& name, bool hasLoc,
               int x, int y);
  uint32_t windowMs_;
  std::map<std::string, Pending> pending_;
};

// Simple cooldown keyed by string: allow() returns true at most once per
// `cooldownMs` for the same key. Used to stop alert spam.
class Cooldown {
 public:
  explicit Cooldown(uint32_t cooldownMs) : cooldownMs_(cooldownMs) {}
  bool allow(uint64_t nowMs, const std::string& key);
  void reset() { last_.clear(); }

 private:
  uint32_t cooldownMs_;
  std::map<std::string, uint64_t> last_;
};

} // namespace bc
