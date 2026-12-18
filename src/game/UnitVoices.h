// BlindCraft - units answering in their own voices.
// SPDX-License-Identifier: MIT
//
// StarCraft plays a unit's "what?" line when you select it and a "yes, sir"
// line when you give it an order, but only for clicks and hotkeys in its
// own interface; orders given through BWAPI are silent. BlindCraft plays the
// same lines from StarCraft's own archives, panned to where the unit is.
#pragma once

#include <map>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include "../core/UnitSounds.h"
#include "../platform/Mpq.h"
#include "Context.h"

namespace bc {

class UnitVoices {
 public:
  explicit UnitVoices(Context& ctx) : ctx_(ctx) {}
  void what(int unitType, float pan);
  void yes(int unitType, float pan);
  // Clicked the same unit again and again: its annoyed lines, like StarCraft.
  void pissed(int unitType, float pan);
  // True once StarCraft's sound tables have been read successfully.
  bool available() { return ready(); }

 private:
  bool ready();
  void play(SoundRange r, float pan);
  std::shared_ptr<const std::vector<float>> load(int soundId);
  bool read(const std::string& name, size_t maxBytes, std::string& out) const;

  Context& ctx_;
  bool tried_ = false;
  std::vector<std::unique_ptr<MpqArchive>> archives_;  // highest priority first
  UnitSounds sounds_;
  std::map<int, std::shared_ptr<const std::vector<float>>> cache_;
  std::mt19937 rng_{std::random_device{}()};
};

} // namespace bc
