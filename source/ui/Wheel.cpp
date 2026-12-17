#include "ui/Wheel.hpp"

#include <3ds.h>
#include <algorithm>
#include <cmath>

#include "core/Input.hpp"
#include "core/Sound.hpp"
#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"

using namespace theme;

int Wheel::norm(int v) const
{
    if (wrap_) return ((v % count_) + count_) % count_;
    return std::clamp(v, 0, count_ - 1);
}

void Wheel::setValue(int v)
{
    pos_ = target_ = (float)norm(v);
    velocity_ = 0;
}

int Wheel::value() const { return norm((int)lroundf(target_)); }

bool Wheel::update(const Input& in, float dt, bool focused)
{
    const int before = value();

    if (focused) {
        if (in.repeated(KEY_UP)) target_ = roundf(target_) - 1;
        if (in.repeated(KEY_DOWN)) target_ = roundf(target_) + 1;
    }

    if (in.touchDown && contains(in.x, in.y)) {
        dragging_ = false;
        lastY_ = in.y;
        velocity_ = 0;
    }
    if (in.touching && in.startedIn(x_, y_, w_, h_)) {
        if (in.dragged) {
            dragging_ = true;
            float dy = (float)(in.y - lastY_);
            pos_ -= dy / itemH_;
            target_ = pos_;
            if (dt > 0) velocity_ = velocity_ * 0.5f + (-dy / itemH_ / dt) * 0.5f;
        }
        lastY_ = in.y;
    }
    if (in.touchUp && in.startedIn(x_, y_, w_, h_)) {
        if (in.tap) {
            // Tap above/below the center row steps by one.
            float rel = (in.y - (y_ + h_ * 0.5f)) / itemH_;
            if (fabsf(rel) > 0.5f) target_ = roundf(target_) + (rel > 0 ? 1 : -1);
        } else {
            target_ = roundf(pos_ + velocity_ * 0.12f);   // fling, then snap
        }
        dragging_ = false;
        velocity_ = 0;
    }

    if (!wrap_) target_ = std::clamp(target_, 0.0f, (float)(count_ - 1));
    if (!dragging_) {
        pos_ += (target_ - pos_) * std::min(1.0f, dt * 16.0f);
        if (fabsf(target_ - pos_) < 0.01f) pos_ = target_;
    } else if (!wrap_) {
        pos_ = std::clamp(pos_, -0.4f, count_ - 0.6f);
    }

    // Keep the numbers small so float precision never drifts.
    if (wrap_ && !dragging_ && pos_ == target_) {
        float n = (float)norm((int)lroundf(target_));
        pos_ = target_ = n;
    }

    const bool changed = value() != before;
    if (changed) sound::play(Sfx::Tap);
    return changed;
}

void Wheel::draw(Gfx& g, const Label& label, bool focused, unsigned accent) const
{
    const float cy = y_ + h_ * 0.5f;
    g.roundRect(x_, y_, w_, h_, 12, hex(0xFFFFFF, 0x90));
    g.roundRect(x_ + 3, cy - itemH_ * 0.5f, w_ - 6, itemH_, 8,
                focused ? fade(accent, 0.28f) : hex(0x24303C, 0x14));

    g.clip(x_, y_, w_, h_);
    const int center = (int)floorf(pos_);
    for (int i = center - 3; i <= center + 4; i++) {
        if (!wrap_ && (i < 0 || i >= count_)) continue;
        float off = (i - pos_) * itemH_;
        float y = cy + off;
        float d = fabsf(off) / (h_ * 0.5f);
        if (d > 1.1f) continue;
        char buf[16];
        label(norm(i), buf, sizeof buf);
        float scale = 0.75f - 0.2f * std::min(1.0f, d);
        u32 color = fade(kInk, std::max(0.15f, 1.0f - d * 0.85f));
        g.text(buf, x_ + w_ * 0.5f, y - g.lineHeight(scale) * 0.5f, scale, color, Align::Center);
    }
    g.unclip();
}
