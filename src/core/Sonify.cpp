// SPDX-License-Identifier: MIT
#include "Sonify.h"

#include <cmath>

namespace bc {

double midiToHz(double note) { return 440.0 * std::pow(2.0, (note - 69.0) / 12.0); }

int rowToMidi(int row, int mapRows, int lowestMidi, int semitoneRange) {
  if (mapRows <= 1) return lowestMidi + semitoneRange / 2;
  if (row < 0) row = 0;
  if (row >= mapRows) row = mapRows - 1;
  // row 0 (north) -> highest note
  const double t = 1.0 - static_cast<double>(row) / (mapRows - 1);
  return lowestMidi + static_cast<int>(std::lround(t * semitoneRange));
}

double rowToHz(int row, int mapRows, int lowestMidi, int semitoneRange) {
  return midiToHz(rowToMidi(row, mapRows, lowestMidi, semitoneRange));
}

} // namespace bc
