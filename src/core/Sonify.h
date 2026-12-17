// BlindCraft - mapping map positions to pitch.
// SPDX-License-Identifier: MIT
#pragma once

namespace bc {

// Equal-tempered frequency of a MIDI note (69 = A4 = 440 Hz).
double midiToHz(double note);

// Pitch for a map row: the north edge is high, the south edge low, spread
// over `semitoneRange` semitones above `lowestMidi`, snapped to whole
// semitones so the same row always gives exactly the same note.
double rowToHz(int row, int mapRows, int lowestMidi = 48, int semitoneRange = 24);

// The MIDI note rowToHz() picked, for "you are on F4" style feedback.
int rowToMidi(int row, int mapRows, int lowestMidi = 48, int semitoneRange = 24);

} // namespace bc
