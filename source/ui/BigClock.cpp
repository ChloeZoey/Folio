#include "ui/BigClock.hpp"

#include <cstdio>

#include "core/Clock.hpp"
#include "core/Settings.hpp"
#include "ui/Gfx.hpp"
#include "ui/Segment.hpp"

float drawBigClock(Gfx& g, float cx, float y, const LocalTime& t, const BigClockStyle& st)
{
    const bool h24 = settings().use24h;
    int hour = t.hour;
    if (!h24) {
        hour %= 12;
        if (hour == 0) hour = 12;
    }
    char hhmm[8];
    snprintf(hhmm, sizeof hhmm, h24 ? "%02d:%02d" : "%2d:%02d", hour, t.minute);
    char ss[4];
    snprintf(ss, sizeof ss, "%02d", t.second);

    const float k = st.size;
    SegmentStyle big;
    big.digitW = 38 * k; big.digitH = 70 * k; big.thickness = 9 * k; big.spacing = 9 * k;
    big.on = st.on; big.off = st.off;
    SegmentStyle small;
    small.digitW = 15 * k; small.digitH = 28 * k; small.thickness = 4 * k; small.spacing = 4 * k;
    small.on = st.accent; small.off = st.off;

    const bool side = st.showSeconds || !h24;
    const float sideW = side ? segmentWidth(ss, small) : 0;
    const float gap = side ? 12 * k : 0;
    const float total = segmentWidth(hhmm, big) + gap + sideW;
    const float x0 = cx - total * 0.5f;

    const float bigW = segmentDraw(g, hhmm, x0, y, big, t.millis < 500);
    if (side) {
        const float sx = x0 + bigW + gap;
        if (!h24) g.text(t.hour < 12 ? "AM" : "PM", sx + sideW * 0.5f, y + 4 * k, 0.62f * k, st.accent, Align::Center);
        if (st.showSeconds) segmentDraw(g, ss, sx, y + big.digitH - small.digitH, small);
    }
    return total;
}
