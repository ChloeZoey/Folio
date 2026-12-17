#pragma once
// Typing digits with the Circle Pad: the stick points at a number on a
// 3 x 3 number-pad layout, with 5 in the middle (stick at rest), 8 up,
// 9 up-right, 1 down-left and so on, and A types it. Scenes with a keypad
// (Calculator, Timer) switch it on and off with SELECT or a chip.

#include <3ds/types.h>

class Gfx;
struct Input;

class StickPad {
public:
    bool on() const { return on_; }
    void setOn(bool on);
    void toggle() { setOn(!on_); }

    // Reads the Circle Pad; returns the digit pointed at (1-9).
    int update();
    int digit() const { return digit_; }

    // The Circle Pad bits, for masking them out of a scene's input while
    // the stick is typing (so lists and dials don't also move).
    static void mask(Input& in);

    // A 3 x 3 pad with the pointed digit lit, centered on (cx, cy).
    void draw(Gfx& g, float cx, float cy, float cell, u32 accent) const;

    // Digit for a stick position (dy positive up); `current` gives hysteresis.
    static int digitAt(int dx, int dy, int current);

private:
    bool on_ = false;
    int digit_ = 5;
    float flash_ = 0.0f;   // brief glow when the digit changes
};
