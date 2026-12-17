#include "ui/Focus.hpp"

#include <3ds.h>
#include <algorithm>
#include <cmath>

#include "core/Input.hpp"
#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"

namespace focus {

int Navigator::nearestTo(float x, float y) const
{
    int best = -1;
    float bd = 1e9f;
    for (size_t i = 0; i < rects_.size(); i++) {
        const Rect& r = rects_[i];
        const float d = std::hypot(r.x + r.w * 0.5f - x, r.y + r.h * 0.5f - y);
        if (d < bd) { bd = d; best = (int)i; }
    }
    return best;
}

// The control in direction (dx, dy) from the current one: closest along the
// direction, with sideways offset counting double.
int Navigator::step(int from, int dx, int dy) const
{
    const Rect& a = rects_[from];
    const float ax = a.x + a.w * 0.5f, ay = a.y + a.h * 0.5f;
    int best = -1;
    float bd = 1e9f;
    for (size_t i = 0; i < rects_.size(); i++) {
        if ((int)i == from) continue;
        const Rect& b = rects_[i];
        const float bx = b.x + b.w * 0.5f, by = b.y + b.h * 0.5f;
        const float along = (bx - ax) * dx + (by - ay) * dy;
        if (along <= 2) continue;
        // Overlap on the other axis counts as aligned.
        float side;
        // plus how far its center is off our line, so a staggered key row
        // (the keyboard's) doesn't beat the next key along the same row.
        if (dx) side = std::max(0.0f, std::max(b.y - (a.y + a.h), a.y - (b.y + b.h))) + 0.6f * std::fabs(by - ay);
        else side = std::max(0.0f, std::max(b.x - (a.x + a.w), a.x - (b.x + b.w))) + 0.6f * std::fabs(bx - ax);
        const float d = along + 2.5f * side;
        if (d < bd) { bd = d; best = (int)i; }
    }
    return best < 0 ? from : best;
}

void Navigator::setRects(const std::vector<Rect>& rects)
{
    rects_ = rects;
    if (visible_) {
        // Same control if it's still there, else the nearest one.
        if (index_ < 0 || index_ >= (int)rects_.size() ||
            std::fabs(rects_[index_].x + rects_[index_].w * 0.5f - lastX_) > 1 ||
            std::fabs(rects_[index_].y + rects_[index_].h * 0.5f - lastY_) > 1)
            index_ = nearestTo(lastX_, lastY_);
    }
}

void Navigator::reset()
{
    visible_ = false;
    index_ = -1;
}

Input Navigator::filter(const Input& in, bool enabled, u32 dirs)
{
    if (!enabled || rects_.empty()) { visible_ = false; return in; }
    if (in.touchDown) { visible_ = false; return in; }
    Input out = in;
    u32 moved = in.repeat & dirs;
    // A Circle Pad pushed a little off straight sets both axes' bits: keep
    // only the axis it's pushed furthest along, so "right" never becomes
    // "down" (which this code would otherwise check first).
    constexpr u32 kH = KEY_LEFT | KEY_RIGHT, kV = KEY_UP | KEY_DOWN;
    if ((in.held & dirs & kH) && (in.held & dirs & kV) && (dirs & (KEY_CPAD_LEFT | KEY_CPAD_RIGHT | KEY_CPAD_UP | KEY_CPAD_DOWN))) {
        circlePosition c;
        hidCircleRead(&c);
        if (std::abs(c.dx) >= std::abs(c.dy)) moved &= ~kV;
        else moved &= ~kH;
    }
    if (moved) {
        if (!visible_ || index_ < 0) {
            visible_ = true;
            index_ = nearestTo(lastX_, lastY_);
        } else {
            int dx = 0, dy = 0;
            if (moved & KEY_UP) dy = -1;   // KEY_UP etc. cover the D-pad and the Circle Pad
            else if (moved & KEY_DOWN) dy = 1;
            else if (moved & KEY_LEFT) dx = -1;
            else dx = 1;
            index_ = step(index_, dx, dy);
        }
    }
    out.down &= ~dirs;
    out.repeat &= ~dirs;
    if (visible_ && index_ >= 0 && index_ < (int)rects_.size()) {
        const Rect& r = rects_[index_];
        lastX_ = r.x + r.w * 0.5f;
        lastY_ = r.y + r.h * 0.5f;
        if (in.pressed(KEY_A)) {   // a tap on the highlighted control
            out.down &= ~KEY_A;
            out.repeat &= ~KEY_A;
            out.tap = out.touchUp = true;
            out.touchDown = out.touching = out.dragged = false;
            out.x = out.startX = (int)lastX_;
            out.y = out.startY = (int)lastY_;
        }
    }
    return out;
}

void Navigator::draw(Gfx& g) const
{
    if (!visible_ || index_ < 0 || index_ >= (int)rects_.size()) return;
    const Rect& r = rects_[index_];
    const u32 c = theme::kAccent;
    const float t = 2.5f;   // outline of four thin bars
    g.roundRect(r.x - 3, r.y - 3, r.w + 6, t, t * 0.5f, c);
    g.roundRect(r.x - 3, r.y + r.h + 3 - t, r.w + 6, t, t * 0.5f, c);
    g.roundRect(r.x - 3, r.y - 3, t, r.h + 6, t * 0.5f, c);
    g.roundRect(r.x + r.w + 3 - t, r.y - 3, t, r.h + 6, t * 0.5f, c);
}

namespace {
std::vector<Rect> g_recording, g_rects;   // being drawn / drawn last frame
bool g_on = false;                         // recording
Navigator g_nav;                           // the App's, on the D-pad
} // namespace

void add(float x, float y, float w, float h)
{
    if (g_on && w > 4 && h > 4) g_recording.push_back({x, y, w, h});
}

const std::vector<Rect>& recorded() { return g_rects; }

void beginRecording() { g_recording.clear(); g_on = true; }

void endRecording()
{
    g_on = false;
    g_rects.swap(g_recording);
    g_nav.setRects(g_rects);
}

void reset() { g_nav.reset(); }

Input filter(const Input& in, bool enabled)
{
    return g_nav.filter(in, enabled, KEY_DUP | KEY_DDOWN | KEY_DLEFT | KEY_DRIGHT);
}

void draw(Gfx& g) { g_nav.draw(g); }

} // namespace focus
