#include "ui/TopScroll.hpp"

#include <3ds.h>
#include <algorithm>
#include <cstdlib>

#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"

namespace {
constexpr int kDeadZone = 25;        // of about ±156
constexpr int kFullTilt = 150;
constexpr float kMaxSpeed = 600;     // px/s at full tilt
} // namespace

float TopScroll::stickSpeed()
{
    circlePosition c;
    hidCircleRead(&c);
    const int d = std::abs((int)c.dy);
    if (d <= kDeadZone) return 0;
    const float t = std::min(1.0f, (float)(d - kDeadZone) / (kFullTilt - kDeadZone));
    return (c.dy > 0 ? -1 : 1) * t * kMaxSpeed;   // stick up shows earlier content
}

void TopScroll::update(float dt)
{
    offset_ = std::clamp(offset_ + stickSpeed() * dt, 0.0f, maxOffset());
}

bool TopScroll::follow(long long key)
{
    if (hasKey_ && key == key_) return false;
    hasKey_ = true;
    key_ = key;
    offset_ = 0;
    return true;
}

void TopScroll::show(float top, float bottom)
{
    pending_ = true;
    showTop_ = top;
    showBottom_ = bottom;
}

float TopScroll::begin(Gfx& g, float x, float y, float w, float h)
{
    viewX_ = x; viewY_ = y; viewW_ = w; viewH_ = h;
    if (pending_) {
        pending_ = false;
        if (showTop_ < offset_) offset_ = showTop_;
        else if (showBottom_ > offset_ + h) offset_ = showBottom_ - h;
        offset_ = std::max(0.0f, offset_);
    }
    g.clip(x, y, w, h);
    return y - offset_;
}

float TopScroll::text(Gfx& g, const std::string& s, float x, float y, float width, float scale, u32 color)
{
    layout_.update(g, s, width, scale);
    const float lh = g.lineHeight(scale);
    for (const TextLayout::Line& l : layout_.lines()) {
        if (visible(y, lh))
            g.text(s.substr(l.start, l.end - l.start).c_str(), x, y, scale, color);
        y += lh;
    }
    return y;
}

void TopScroll::clip(Gfx& g, float x, float y, float w, float h) const
{
    const float x0 = std::max(x, viewX_), y0 = std::max(y, viewY_);
    const float x1 = std::min(x + w, viewX_ + viewW_), y1 = std::min(y + h, viewY_ + viewH_);
    g.clip(x0, y0, std::max(0.0f, x1 - x0), std::max(0.0f, y1 - y0));
}

void TopScroll::unclip(Gfx& g) const
{
    g.clip(viewX_, viewY_, viewW_, viewH_);
}

void TopScroll::end(Gfx& g, float contentBottom)
{
    g.unclip();
    contentH_ = contentBottom + offset_ - viewY_;
    offset_ = std::clamp(offset_, 0.0f, maxOffset());
    drawBar(g, viewX_ + viewW_, viewY_, viewH_, contentH_, offset_);
}

void TopScroll::drawBar(Gfx& g, float right, float y, float h, float contentH, float offset)
{
    if (contentH <= h + 1) return;
    const float barH = std::max(16.0f, h * h / contentH);
    const float barY = y + (h - barH) * std::clamp(offset / (contentH - h), 0.0f, 1.0f);
    g.roundRect(right - 4, barY, 3, barH, 1.5f, theme::inkA(0x40));
}
