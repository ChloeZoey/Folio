#pragma once
// The large LCD-style clock (launcher, Clock app, nightstand). Respects the
// 12/24-hour setting; shows seconds and AM/PM in a small column on the right.

#include <3ds/types.h>

class Gfx;
struct LocalTime;

struct BigClockStyle {
    float size = 1.0f;          // 1.0 = 70px tall digits
    u32 on;
    u32 off;
    u32 accent;                 // seconds + AM/PM
    bool showSeconds = true;
};

// Draws centered horizontally on cx with its top at y. Returns total width.
float drawBigClock(Gfx& g, float cx, float y, const LocalTime& t, const BigClockStyle& style);
