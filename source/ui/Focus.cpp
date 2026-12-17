#include "ui/Focus.hpp"

#include <3ds.h>
#include <cmath>

#include "core/Input.hpp"
#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"

namespace focus {
namespace {
struct Rect { float x, y, w, h; };
std::vector<Rect> g_recording, g_rects;   // being drawn / drawn last frame
bool g_on = false;                         // recording
bool g_visible = false;
int g_index = -1;
float g_lastX = 160, g_lastY = 120;        // keeps the highlight in place when the layout changes

int nearestTo(float x, float y)
{
    int best = -1;
    float bd = 1e9f;
    for (size_t i = 0; i < g_rects.size(); i++) {
        const Rect& r = g_rects[i];
        const float d = std::hypot(r.x + r.w * 0.5f - x, r.y + r.h * 0.5f - y);
        if (d < bd) { bd = d; best = (int)i; }
    }
    return best;
}

// The control in direction (dx, dy) from the current one: closest along the
// direction, with sideways offset counting double.
int step(int from, int dx, int dy)
{
    const Rect& a = g_rects[from];
    const float ax = a.x + a.w * 0.5f, ay = a.y + a.h * 0.5f;
    int best = -1;
    float bd = 1e9f;
    for (size_t i = 0; i < g_rects.size(); i++) {
        if ((int)i == from) continue;
        const Rect& b = g_rects[i];
        const float bx = b.x + b.w * 0.5f, by = b.y + b.h * 0.5f;
        const float along = (bx - ax) * dx + (by - ay) * dy;
        if (along <= 2) continue;
        // Overlap on the other axis counts as aligned.
        float side;
        if (dx) side = std::max(0.0f, std::max(b.y - (a.y + a.h), a.y - (b.y + b.h)));
        else side = std::max(0.0f, std::max(b.x - (a.x + a.w), a.x - (b.x + b.w)));
        const float d = along + 2.5f * side;
        if (d < bd) { bd = d; best = (int)i; }
    }
    return best < 0 ? from : best;
}
} // namespace

void add(float x, float y, float w, float h)
{
    if (g_on && w > 4 && h > 4) g_recording.push_back({x, y, w, h});
}

void beginRecording() { g_recording.clear(); g_on = true; }

void endRecording()
{
    g_on = false;
    g_rects.swap(g_recording);
    if (g_visible) {
        // Same control if it's still there, else the nearest one.
        if (g_index < 0 || g_index >= (int)g_rects.size() ||
            std::fabs(g_rects[g_index].x + g_rects[g_index].w * 0.5f - g_lastX) > 1 ||
            std::fabs(g_rects[g_index].y + g_rects[g_index].h * 0.5f - g_lastY) > 1)
            g_index = nearestTo(g_lastX, g_lastY);
    }
}

void reset()
{
    g_visible = false;
    g_index = -1;
}

Input filter(const Input& in, bool enabled)
{
    if (!enabled || g_rects.empty()) { g_visible = false; return in; }
    if (in.touchDown) { g_visible = false; return in; }
    Input out = in;
    const u32 dirs = KEY_DUP | KEY_DDOWN | KEY_DLEFT | KEY_DRIGHT;
    if (in.repeat & dirs) {
        if (!g_visible || g_index < 0) {
            g_visible = true;
            g_index = nearestTo(g_lastX, g_lastY);
        } else {
            int dx = 0, dy = 0;
            if (in.repeat & KEY_DUP) dy = -1;
            else if (in.repeat & KEY_DDOWN) dy = 1;
            else if (in.repeat & KEY_DLEFT) dx = -1;
            else dx = 1;
            g_index = step(g_index, dx, dy);
        }
    }
    out.down &= ~dirs;
    out.repeat &= ~dirs;
    if (g_visible && g_index >= 0 && g_index < (int)g_rects.size()) {
        const Rect& r = g_rects[g_index];
        g_lastX = r.x + r.w * 0.5f;
        g_lastY = r.y + r.h * 0.5f;
        if (in.pressed(KEY_A)) {   // a tap on the highlighted control
            out.down &= ~KEY_A;
            out.repeat &= ~KEY_A;
            out.tap = out.touchUp = true;
            out.touchDown = out.touching = out.dragged = false;
            out.x = out.startX = (int)g_lastX;
            out.y = out.startY = (int)g_lastY;
        }
    }
    return out;
}

void draw(Gfx& g)
{
    if (!g_visible || g_index < 0 || g_index >= (int)g_rects.size()) return;
    const Rect& r = g_rects[g_index];
    const u32 c = theme::kAccent;
    const float t = 2.5f;   // outline of four thin bars
    g.roundRect(r.x - 3, r.y - 3, r.w + 6, t, t * 0.5f, c);
    g.roundRect(r.x - 3, r.y + r.h + 3 - t, r.w + 6, t, t * 0.5f, c);
    g.roundRect(r.x - 3, r.y - 3, t, r.h + 6, t * 0.5f, c);
    g.roundRect(r.x + r.w + 3 - t, r.y - 3, t, r.h + 6, t * 0.5f, c);
}

} // namespace focus
