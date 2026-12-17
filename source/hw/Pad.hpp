#pragma once
// Geometry of the handwriting pad on the bottom screen, shared by the
// handwriting input method and the sample recorder so recorded ink means
// exactly what live ink means. Ink is converted to the recognizer's line
// units (x-height 1, baseline 0) by toLine().

#include "hw/Handwriting.hpp"

namespace hwpad {

constexpr float kPadX = 4, kPadY = 64, kPadW = 312, kPadH = 142;
constexpr float kBaseline = 162;   // guide lines
constexpr float kXHeight = 32;     // pixels per line unit

inline hw::P toLine(float px, float py) { return {(px - kPadX) / kXHeight, (py - kBaseline) / kXHeight}; }

} // namespace hwpad
