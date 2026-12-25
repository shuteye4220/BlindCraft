// BlindCraft - earcons (short synthesised sounds), positioned in stereo.
// SPDX-License-Identifier: MIT
//
// All sounds are generated in code, so there are no sound files to license
// or ship. Conventions, used everywhere:
//   - left/right pan = east/west position on the map (or relative to the
//     cursor for alerts)
//   - pitch while moving the cursor = north/south row: the north edge is
//     two octaves above the south edge, in exact semitones
//   - timbre = what is there: smooth tone for open ground, hollow tone for
//     high ground, a dull thud for cliffs and water, a faint tone for
//     unexplored ground
#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "../core/MoveSound.h"

namespace bc {

enum class Terrain { Low, High, Unwalkable, Unexplored };
enum class ObjectKind { Own, Ally, Enemy, Resource, Neutral };

// Cues that can be replaced by a recorded sound (e.g. one of StarCraft's).
// Cursor steps and "something here" stay tones: their pitch and pan carry
// the position.
enum class Cue : uint8_t { MenuMove, MenuWrap, Select, Deselect, CommandOk, Error, Alert, Complete, ModeChange, Edge,
                           Buildable, Placed, Count };

class Audio {
 public:
  Audio();
  ~Audio();
  Audio(const Audio&) = delete;
  Audio& operator=(const Audio&) = delete;

  bool start(float volume);
  void shutdown();
  void setVolume(float v);
  float volume() const;
  void setEnabled(bool on) { enabled_ = on; }
  bool enabled() const { return enabled_; }

  // pan: -1 left .. +1 right
  void cursorStep(Terrain t, double hz, float pan);
  void objectHere(ObjectKind k, float pan);
  void edge(float pan);
  void alert(float pan);
  void complete();
  void error();
  void menuMove();
  void menuWrap();
  void modeChange();
  void select();
  void deselect();
  void commandOk();
  // Soft chime: you can build on this tile (or square).
  void buildable(float pan);
  // A recorded sound (mono, 44.1 kHz), e.g. a unit's voice line. Starting
  // one stops the previous one, as StarCraft only lets one unit talk.
  void playVoice(std::shared_ptr<const std::vector<float>> samples, float pan, float gain);
  // Use a recording for a cue (null: back to BlindCraft's tone).
  void setCue(Cue c, std::shared_ptr<const std::vector<float>> samples);
  bool hasCue(Cue c) const { return cues_[static_cast<size_t>(c)] != nullptr; }
  // Play a recording without stopping a unit's voice.
  void playSound(std::shared_ptr<const std::vector<float>> samples, float pan, float gain);

  // Moving units. One footstep of a walking group (enemies get a low
  // undertone), `delayMs` from now so a squad's steps don't land together.
  void footstep(Gait g, float pan, float gain, bool enemy, int delayMs = 0);
  // A continuous hum for hovering or flying units, one per slot (0 to
  // kHumSlots-1). It glides to the new pitch, pan and loudness; gain 0
  // fades it out.
  static constexpr int kHumSlots = 4;
  void setHum(int slot, Gait g, double hz, float pan, float gain);
  static constexpr unsigned kSampleRate = 44100;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
  bool enabled_ = true;
  std::shared_ptr<const std::vector<float>> cues_[static_cast<size_t>(Cue::Count)];
  bool cue(Cue c, float pan = 0, float gain = 0.5f);  // true if a recording played
};

} // namespace bc
