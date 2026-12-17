#include "core/Input.hpp"

#include <3ds.h>

namespace {
constexpr int kTapSlop = 8;   // pixels the stylus may wander and still count as a tap
bool g_holdConsumed = false;  // the current touch's long press was used
}

void Input::consumeLongPress() const { g_holdConsumed = true; }

void Input::scan()
{
    hidScanInput();
    down = hidKeysDown();
    held = hidKeysHeld();
    up = hidKeysUp();
    repeat = hidKeysDownRepeat();

    touching = (held & KEY_TOUCH) != 0;
    touchDown = (down & KEY_TOUCH) != 0;
    touchUp = (up & KEY_TOUCH) != 0;

    if (touching) {
        touchPosition tp;
        hidTouchRead(&tp);
        x = tp.px;
        y = tp.py;
    }
    // On release hidTouchRead reports (0,0), so x/y keep the last real point.

    const u64 now = osGetTime();
    if (touchDown) {
        startX = x;
        startY = y;
        dragged = false;
        longPressed = false;
        g_holdConsumed = false;
        touchStartMs = now;
    }
    if (touching && !dragged) {
        int dx = x - startX, dy = y - startY;
        if (dx * dx + dy * dy > kTapSlop * kTapSlop) dragged = true;
    }
    longPress = touching && !dragged && !longPressed && now - touchStartMs >= kLongPressMs;
    if (longPress) longPressed = true;
    tap = touchUp && !dragged && !(longPressed && g_holdConsumed);
}
