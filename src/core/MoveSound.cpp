// SPDX-License-Identifier: MIT
#include "MoveSound.h"

#include <algorithm>
#include <cmath>

namespace bc {

int stepIntervalFrames(Gait g, double pxPerFrame) {
  if (pxPerFrame < 0.5) pxPerFrame = 0.5;
  double frames = 40.0 / pxPerFrame;  // Marine: 10 frames
  if (g == Gait::Skitter) frames *= 0.6;
  if (g == Gait::Heavy) frames *= 1.6;
  const int f = static_cast<int>(std::lround(frames));
  return std::clamp(f, 4, 30);
}

float groupGain(int count, double tiles) {
  if (count <= 0) return 0.0f;
  const float crowd = 0.6f + 0.4f * static_cast<float>(std::min(count, 6)) / 6.0f;
  const double d = std::clamp(tiles, 0.0, 30.0);
  const float dist = static_cast<float>(1.0 - d / 40.0);  // 30 tiles away: a quarter
  return crowd * dist;
}

double humHz(Gait g, bool enemy, double pxPerFrame) {
  const double base = g == Gait::Air ? 520.0 : 120.0;  // air: noise cut-off; hover: hum pitch
  const double speed = std::clamp(pxPerFrame / 6.0, 0.0, 1.5);
  return base * (0.8 + 0.4 * speed) * (enemy ? 0.75 : 1.0);
}

} // namespace bc
