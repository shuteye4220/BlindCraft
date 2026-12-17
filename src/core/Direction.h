// BlindCraft - compass directions and distances between map points.
// SPDX-License-Identifier: MIT
//
// StarCraft maps have y growing downwards, so "north" is smaller y.
#pragma once

#include <string>

namespace bc {

enum class Compass { Here, N, NE, E, SE, S, SW, W, NW };

struct Bearing {
  Compass dir = Compass::Here;
  int distance = 0;  // in the same units as the inputs (we use tiles), rounded
};

// Bearing from (fromX, fromY) to (toX, toY). Within `hereRadius` counts as Here.
Bearing bearing(int fromX, int fromY, int toX, int toY, int hereRadius = 1);

// Lang key for a compass point, e.g. "DIR_NE".
const char* compassKey(Compass c);

// Stereo pan for a point relative to a listener, -1 (left) .. +1 (right).
// `span` is the distance that maps to fully left/right.
float panFor(int listenerX, int targetX, int span);

// Rough nine-way area of the map ("north-west corner", "centre", ...), used
// for "you start in the north-west". Returns a compass value; Here = centre.
Compass mapArea(int x, int y, int mapW, int mapH);

} // namespace bc
