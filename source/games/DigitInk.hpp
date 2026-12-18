#pragma once
// Reading one handwritten digit (1..9) with Folio's handwriting recognizer,
// for Sudoku's Write mode. The ink can be any size and anywhere on the
// screen: it is scaled so it stands as tall as a capital on the writing
// line. Pure (no 3DS calls): host-tested in tests/sudoku_test.cpp.

#include <string>
#include <vector>

#include "hw/Handwriting.hpp"

namespace digitink {

// The digit a recognizer candidate stands for, counting look-alikes the
// recognizer may prefer for a quickly written digit (l or I for 1, Z for 2,
// S for 5, b for 6, g or q for 9...). 0 for anything else.
int digitFor(const std::string& ch);

// Strokes in screen pixels -> 1..9, or 0 if nothing reads as a digit.
int read(const hw::Recognizer& rec, const std::vector<hw::Stroke>& pixels);

} // namespace digitink
