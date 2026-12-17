#pragma once
// Seven-segment "LCD" digits for big clock and timer readouts.
// Unlit segments are drawn faintly, like a real LCD, which also keeps the
// layout from jumping when digits change.

#include <3ds/types.h>

class Gfx;

struct SegmentStyle {
    float digitW = 30.0f;
    float digitH = 56.0f;
    float thickness = 7.0f;
    float spacing = 8.0f;   // gap between characters
    u32 on;
    u32 off;
};

// Supported characters: 0-9, ':' (colon), ' ' (blank digit), '-' (dash).
// colonLit lets callers blink the colon.
float segmentDraw(Gfx& g, const char* s, float x, float y, const SegmentStyle& st, bool colonLit = true);
float segmentWidth(const char* s, const SegmentStyle& st);
