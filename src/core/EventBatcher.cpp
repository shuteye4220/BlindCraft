// SPDX-License-Identifier: MIT
#include "EventBatcher.h"

#include <algorithm>

namespace bc {

namespace {
// A runaway source (e.g. hundreds of interceptors) must not grow a batch
// without bound; past this many distinct names the rest are folded in.
constexpr size_t kMaxDistinctNames = 12;
constexpr size_t kMaxPendingCategories = 64;
}  // namespace

int Batch::total() const {
  int t = 0;
  for (const auto& i : items) t += i.count;
  return t;
}

void EventBatcher::add(uint64_t nowMs, const std::string& category, const std::string& name) {
  addImpl(nowMs, category, name, false, 0, 0);
}

void EventBatcher::add(uint64_t nowMs, const std::string& category, const std::string& name,
                       int x, int y) {
  addImpl(nowMs, category, name, true, x, y);
}

void EventBatcher::addImpl(uint64_t nowMs, const std::string& category, const std::string& name,
                           bool hasLoc, int x, int y) {
  auto it = pending_.find(category);
  if (it == pending_.end()) {
    if (pending_.size() >= kMaxPendingCategories) return;
    Pending p;
    p.firstMs = nowMs;
    p.batch.category = category;
    p.batch.hasLocation = hasLoc;
    p.batch.x = x;
    p.batch.y = y;
    it = pending_.emplace(category, std::move(p)).first;
  } else if (!it->second.batch.hasLocation && hasLoc) {
    it->second.batch.hasLocation = true;
    it->second.batch.x = x;
    it->second.batch.y = y;
  }
  auto& items = it->second.batch.items;
  auto found = std::find_if(items.begin(), items.end(),
                            [&](const BatchItem& i) { return i.name == name; });
  if (found != items.end()) {
    ++found->count;
  } else if (items.size() < kMaxDistinctNames) {
    items.push_back({name, 1});
  } else {
    // Fold the overflow into one "others" entry (name "*").
    if (items.back().name != "*") items.push_back({"*", 0});
    ++items.back().count;
  }
}

std::vector<Batch> EventBatcher::take(uint64_t nowMs) {
  std::vector<std::pair<uint64_t, Batch>> ready;
  for (auto it = pending_.begin(); it != pending_.end();) {
    if (nowMs >= it->second.firstMs + windowMs_) {
      ready.emplace_back(it->second.firstMs, std::move(it->second.batch));
      it = pending_.erase(it);
    } else {
      ++it;
    }
  }
  std::stable_sort(ready.begin(), ready.end(),
                   [](const auto& a, const auto& b) { return a.first < b.first; });
  std::vector<Batch> out;
  out.reserve(ready.size());
  for (auto& r : ready) out.push_back(std::move(r.second));
  return out;
}

std::vector<Batch> EventBatcher::takeAll() {
  return take(UINT64_MAX - windowMs_);
}

bool Cooldown::allow(uint64_t nowMs, const std::string& key) {
  auto it = last_.find(key);
  if (it != last_.end() && nowMs < it->second + cooldownMs_) return false;
  if (last_.size() > 4096) last_.clear();  // bounded; worst case one repeat alert
  last_[key] = nowMs;
  return true;
}

} // namespace bc
