#pragma once
// Playing cards drawn from primitives (no textures): faces with the rank and
// suit in the corner and a large suit below, backs, empty places and the
// suit symbols. Built from rectangles and triangles only (no trig per card),
// so a full table stays cheap on the Old 3DS.

#include <3ds/types.h>

class Gfx;

namespace cards {

extern const u32 kRed;

// suit 0 spades, 1 hearts, 2 diamonds, 3 clubs; centered on (cx, cy), `size` tall.
void suit(Gfx& g, int suit, float cx, float cy, float size, u32 color);

// A card 0..51 (suit * 13 + rank). `shown` is how much of it is uncovered
// from the top: below about half a card the middle isn't drawn.
void face(Gfx& g, int card, float x, float y, float w, float h, float shown);
void back(Gfx& g, float x, float y, float w, float h, float shown, u32 color);
void slot(Gfx& g, float x, float y, float w, float h);   // an empty place

const char* rankName(int rank);   // "A", "2" ... "10", "J", "Q", "K"

} // namespace cards
