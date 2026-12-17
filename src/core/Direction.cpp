// SPDX-License-Identifier: MIT
#include "Direction.h"

#include <cmath>

namespace bc {

Bearing bearing(int fromX, int fromY, int toX, int toY, int hereRadius) {
  const double dx = static_cast<double>(toX) - fromX;
  const double dy = static_cast<double>(toY) - fromY;
  Bearing b;
  const double dist = std::sqrt(dx * dx + dy * dy);
  b.distance = static_cast<int>(std::lround(dist));
  if (dist <= hereRadius) {
    b.dir = Compass::Here;
    return b;
  }
  // atan2 with north = up: angle 0 = north, clockwise positive.
  double deg = std::atan2(dx, -dy) * 180.0 / 3.14159265358979323846;
  if (deg < 0) deg += 360.0;
  const int sector = static_cast<int>(std::floor((deg + 22.5) / 45.0)) % 8;
  static const Compass order[8] = {Compass::N,  Compass::NE, Compass::E, Compass::SE,
                                   Compass::S,  Compass::SW, Compass::W, Compass::NW};
  b.dir = order[sector];
  return b;
}

const char* compassKey(Compass c) {
  switch (c) {
    case Compass::N: return "DIR_N";
    case Compass::NE: return "DIR_NE";
    case Compass::E: return "DIR_E";
    case Compass::SE: return "DIR_SE";
    case Compass::S: return "DIR_S";
    case Compass::SW: return "DIR_SW";
    case Compass::W: return "DIR_W";
    case Compass::NW: return "DIR_NW";
    case Compass::Here: break;
  }
  return "DIR_HERE";
}

float panFor(int listenerX, int targetX, int span) {
  if (span <= 0) return 0.0f;
  float p = static_cast<float>(targetX - listenerX) / static_cast<float>(span);
  if (p < -1.0f) p = -1.0f;
  if (p > 1.0f) p = 1.0f;
  return p;
}

Compass mapArea(int x, int y, int mapW, int mapH) {
  if (mapW <= 0 || mapH <= 0) return Compass::Here;
  const int col = x * 3 / mapW;  // 0,1,2
  const int row = y * 3 / mapH;
  static const Compass grid[3][3] = {{Compass::NW, Compass::N, Compass::NE},
                                     {Compass::W, Compass::Here, Compass::E},
                                     {Compass::SW, Compass::S, Compass::SE}};
  const int r = row < 0 ? 0 : row > 2 ? 2 : row;
  const int c = col < 0 ? 0 : col > 2 ? 2 : col;
  return grid[r][c];
}

} // namespace bc
