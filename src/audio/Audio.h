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

#include <memory>
#include <vector>

namespace bc {

enum class Terrain { Low, High, Unwalkable, Unexplored };
enum class ObjectKind { Own, Ally, Enemy, Resource, Neutral };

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
  static constexpr unsigned kSampleRate = 44100;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
  bool enabled_ = true;
};

} // namespace bc
