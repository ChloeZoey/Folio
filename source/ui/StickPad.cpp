#include "ui/StickPad.hpp"

#include <3ds.h>
#include <cmath>
#include <cstdio>

#include "core/Input.hpp"
#include "core/Sound.hpp"
#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"
#include "ui/Widgets.hpp"

using namespace theme;

namespace {
constexpr int kEnter = 56;   // push this far (of ~156) to leave the middle 5
constexpr int kLeave = 40;   // and come back within this to return to it
// Directions counter-clockwise from right, 45 degrees apart.
constexpr int kRing[8] = {6, 9, 8, 7, 4, 1, 2, 3};
constexpr u32 kStickKeys = KEY_CPAD_UP | KEY_CPAD_DOWN | KEY_CPAD_LEFT | KEY_CPAD_RIGHT;
}

void StickPad::setOn(bool on)
{
    on_ = on;
    digit_ = 5;
}

int StickPad::digitAt(int dx, int dy, int current)
{
    const float r = std::sqrt((float)(dx * dx + dy * dy));
    if (r < (current == 5 ? kEnter : kLeave)) return 5;
    const float a = std::atan2((float)dy, (float)dx);          // 0 = right, CCW
    int sector = (int)std::lround(a / (float)(M_PI / 4)) & 7;
    // Hysteresis between neighbours: keep the current direction until the
    // stick is clearly (8 degrees) into the next sector.
    for (int s = 0; s < 8; s++) {
        if (kRing[s] != current) continue;
        float off = a - s * (float)(M_PI / 4);
        while (off > (float)M_PI) off -= 2 * (float)M_PI;
        while (off < -(float)M_PI) off += 2 * (float)M_PI;
        if (std::fabs(off) < (float)(M_PI / 8) + 0.14f) sector = s;
    }
    return kRing[sector];
}

int StickPad::update()
{
    if (!on_) return digit_;
    circlePosition c;
    hidCircleRead(&c);
    const int d = digitAt(c.dx, c.dy, digit_);
    if (d != digit_) {
        digit_ = d;
        sound::play(Sfx::Tap);
    }
    return digit_;
}

void StickPad::mask(Input& in)
{
    in.down &= ~kStickKeys;
    in.held &= ~kStickKeys;
    in.up &= ~kStickKeys;
    in.repeat &= ~kStickKeys;
}
