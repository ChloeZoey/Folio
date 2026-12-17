#pragma once
// Quick-action wheel on the New 3DS C-stick, owned by App and drawn over
// whatever is on screen. Push the stick any way and the wheel appears; point
// at a slice and let go to run it. Letting go before pointing far enough (or
// pressing B) closes it without doing anything.
//
// A shortcut only: every action is also reachable from the launcher and the
// apps. Consoles without a C-stick (Old 3DS / 2DS) never see it.

#include <3ds/types.h>

class App;
class Gfx;
struct Input;

class RadialMenu {
public:
    // Call every frame. `allowed` is false whenever the wheel must not be up
    // (transitions, lock screen, scenes that keep START for themselves...);
    // it then closes. Returns true while the wheel has the input, so the
    // scene below gets none this frame.
    bool update(App& app, const Input& in, float dt, bool allowed);

    // Draws on top of everything (call last, per screen).
    void draw(Gfx& g, App& app) const;

    static constexpr int kSlices = 8;

private:
    void close(bool needCenter);
    void activate(App& app, int slice);

    bool open_ = false;
    bool needCenter_ = false;   // ignore the stick until it's back in the middle
    int sel_ = -1;              // highlighted slice, -1 = none
    int fired_ = -1;            // slice being activated (flashes while fading out)
    float alpha_ = 0.0f;        // 0..1 fade
    float sx_ = 0.0f, sy_ = 0.0f;   // stick, normalized to -1..1 (y down, like the screen)
};
