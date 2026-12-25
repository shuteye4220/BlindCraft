// BlindCraft - footsteps and engine sounds for moving units: the numbers.
// SPDX-License-Identifier: MIT
//
// How a moving group sounds: which kind of sound a unit makes, how often a
// group's footsteps fall, and how loud it is. Kept apart from BWAPI and the
// mixer so it can be tested.
#pragma once

#include <cstdint>

namespace bc {

// Footsteps for walkers; a continuous sound for hovering and flying units.
enum class Gait : uint8_t { Light, Skitter, Heavy, Hover, Air, None };

constexpr bool isStepGait(Gait g) { return g == Gait::Light || g == Gait::Skitter || g == Gait::Heavy; }

// Game frames between a group's steps at `pxPerFrame` (BWAPI's speed): a
// Marine at 4 px a frame steps about every 10 frames, a Zergling quicker.
int stepIntervalFrames(Gait g, double pxPerFrame);

// Loudness of a group of `count` moving units `tiles` away from where you
// are looking, before the movement-sound volume: more units are a little
// louder, far ones quieter, never quite silent within the area.
float groupGain(int count, double tiles);

// Pitch of a hover or air hum, rising a little with speed.
double humHz(Gait g, bool enemy, double pxPerFrame);

} // namespace bc
