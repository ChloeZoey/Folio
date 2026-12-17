#pragma once
// Per-frame snapshot of buttons and touch, with tap/drag detection.

#include <3ds/types.h>

struct Input {
    u32 down = 0;     // pressed this frame
    u32 held = 0;     // currently held
    u32 up = 0;       // released this frame
    u32 repeat = 0;   // pressed this frame, or auto-repeating while held

    bool touching = false;
    bool touchDown = false;   // stylus touched this frame
    bool touchUp = false;     // stylus lifted this frame
    bool tap = false;         // lifted this frame without having dragged (unless a
                              // long press was used for something, see below)
    bool longPress = false;   // held still for kLongPressMs: true for that one frame
    bool longPressed = false; // the current/last touch was a long press
    bool dragged = false;     // moved past the tap threshold since touchDown

    int x = 0, y = 0;             // current touch point (last known after lift)
    int startX = 0, startY = 0;   // where the current/last touch began

    static constexpr u64 kLongPressMs = 500;
    u64 touchStartMs = 0;

    void scan();

    // A scene that acts on longPress (a list opening an item's menu) calls
    // this so lifting the stylus afterwards isn't also a tap. Without it a
    // long hold still ends in a tap, so big buttons can be held and act on
    // release.
    void consumeLongPress() const;

    bool pressed(u32 keys) const { return (down & keys) != 0; }
    bool repeated(u32 keys) const { return (repeat & keys) != 0; }

    // Current (or last) touch point lies inside the rect.
    bool touchIn(float rx, float ry, float rw, float rh) const
    {
        return x >= rx && x < rx + rw && y >= ry && y < ry + rh;
    }
    bool startedIn(float rx, float ry, float rw, float rh) const
    {
        return startX >= rx && startX < rx + rw && startY >= ry && startY < ry + rh;
    }
    // Stylus is down and was put down inside the rect (for "pressed" visuals).
    bool holdingIn(float rx, float ry, float rw, float rh) const
    {
        return touching && startedIn(rx, ry, rw, rh) && touchIn(rx, ry, rw, rh);
    }
    // A completed tap that began and ended inside the rect.
    bool tappedIn(float rx, float ry, float rw, float rh) const
    {
        return tap && startedIn(rx, ry, rw, rh) && touchIn(rx, ry, rw, rh);
    }
};
