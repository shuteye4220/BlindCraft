// BlindCraft - a map's layout in a few facts, for "about this map".
// SPDX-License-Identifier: MIT
//
// Works on plain grids so it can be tested without StarCraft: the game side
// fills MapGrid from BWAPI (walkable ground, ground height, start
// locations, resources) and turns MapFacts into words.
#pragma once

#include <cstdint>
#include <vector>

namespace bc {

struct GridPoint {
  int x = 0, y = 0;
};

struct MapGrid {
  int width = 0, height = 0;          // in tiles
  std::vector<uint8_t> walkable;      // width*height, 1 = ground units can stand here
  std::vector<uint8_t> level;         // width*height, 0 low, 1 high, 2 very high ground
  std::vector<GridPoint> starts;      // start locations (top-left of the base)
  int you = -1;                       // index into starts, -1 if none
  std::vector<GridPoint> minerals;    // mineral fields
  std::vector<GridPoint> geysers;     // vespene geysers
};

struct BaseSite {
  GridPoint at;         // middle of the resources
  int minerals = 0, geysers = 0;
  int start = -1;       // index into starts when this is a start location's base
  int land = -1;        // index into MapFacts::lands
};

struct MapFacts {
  // Separate pieces of ground (only ones of real size), biggest first:
  // more than one means some places can only be reached by air.
  struct Land {
    int tiles = 0;
    int starts = 0;
    GridPoint middle;
  };
  std::vector<Land> lands;
  int yourLand = -1;
  // Share of walkable ground at each level (percent).
  int lowPct = 0, highPct = 0, veryHighPct = 0;
  int yourLevel = -1;     // ground level of your start location
  int centreLevel = -1;   // ground level at (or nearest walkable to) the centre
  bool centreWalkable = false;
  int startsOnHigherGround = 0;  // start locations above the centre's level
  std::vector<BaseSite> bases;   // resource groups: start bases and expansions
};

MapFacts analyseMap(const MapGrid& g);

} // namespace bc
