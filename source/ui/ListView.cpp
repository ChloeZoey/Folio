#include "ui/ListView.hpp"

#include <3ds.h>
#include <algorithm>
#include <cmath>

#include "core/Input.hpp"
#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"

void ListView::setCount(int count)
{
    count_ = std::max(0, count);
    if (selected_ >= count_) selected_ = std::max(0, count_ - 1);
    scroll_ = std::clamp(scroll_, 0.0f, maxScroll());
    target_ = std::clamp(target_, 0.0f, maxScroll());
}

float ListView::maxScroll() const
{
    return std::max(0.0f, count_ * rowH_ - h_);
}

void ListView::setSelected(int index, bool scrollTo)
{
    if (count_ == 0) { selected_ = 0; return; }
    selected_ = std::clamp(index, 0, count_ - 1);
    if (scrollTo) ensureVisible(selected_);
}

void ListView::ensureVisible(int index)
{
    float top = index * rowH_, bottom = top + rowH_;
    float t = scroll_;
    if (top < t) t = top;
    else if (bottom > t + h_) t = bottom - h_;
    target_ = std::clamp(t, 0.0f, maxScroll());
    animating_ = true;
    velocity_ = 0;
}

void ListView::scrollBy(float dy)
{
    if (dy == 0 || count_ == 0) return;
    scroll_ = std::clamp(scroll_ + dy, 0.0f, maxScroll());
    target_ = scroll_;
    animating_ = false;
    velocity_ = 0;
    // Keep the selection on a row that is fully in view.
    const int first = std::min(count_ - 1, (int)ceilf(scroll_ / rowH_ - 0.01f));
    const int last = std::clamp((int)floorf((scroll_ + h_) / rowH_ + 0.01f) - 1, first, count_ - 1);
    selected_ = std::clamp(selected_, first, last);
}

int ListView::rowAt(float px, float py) const
{
    if (px < x_ || px >= x_ + w_ || py < y_ || py >= y_ + h_) return -1;
    int i = (int)((py - y_ + scroll_) / rowH_);
    return (i >= 0 && i < count_) ? i : -1;
}

int ListView::update(const Input& in, float dt, int flags, bool aActivates)
{
    int activated = -1;
    longPressed_ = -1;

    if (flags & kDpad && count_ > 0) {
        const u32 up = dpadOnly_ ? KEY_DUP : KEY_UP, down = dpadOnly_ ? KEY_DDOWN : KEY_DOWN;
        if (in.repeated(up) && selected_ > 0) setSelected(selected_ - 1);
        if (in.repeated(down) && selected_ < count_ - 1) setSelected(selected_ + 1);
        if (aActivates && in.pressed(KEY_A)) activated = selected_;
    }

    if (flags & kTouch) {
        if (in.touchDown && in.touchIn(x_, y_, w_, h_)) {
            dragging_ = false;
            pressed_ = rowAt(in.x, in.y);
            lastTouchY_ = in.y;
            velocity_ = 0;
            animating_ = false;
        }
        if (in.touching && in.startedIn(x_, y_, w_, h_)) {
            if (in.dragged) {
                dragging_ = true;
                pressed_ = -1;
                float dy = (float)(in.y - lastTouchY_);
                scroll_ = std::clamp(scroll_ - dy, 0.0f, maxScroll());
                if (dt > 0) velocity_ = velocity_ * 0.5f + (-dy / dt) * 0.5f;
            }
            lastTouchY_ = in.y;
        }
        if (in.longPress && in.startedIn(x_, y_, w_, h_)) {
            const int row = rowAt(in.x, in.y);
            if (row >= 0) { selected_ = row; longPressed_ = row; in.consumeLongPress(); }
            pressed_ = -1;
            lastTapRow_ = -1;
        }
        if (in.touchUp) {
            if (in.tap && in.startedIn(x_, y_, w_, h_)) {
                int row = rowAt(in.x, in.y);
                if (row >= 0 && !selectFirst_) { selected_ = row; activated = row; }
                else if (row >= 0) {
                    const u64 now = osGetTime();
                    if (row == lastTapRow_ && now - lastTapMs_ < 450) { activated = row; lastTapRow_ = -1; }
                    else { lastTapRow_ = row; lastTapMs_ = now; }
                    selected_ = row;
                }
            }
            dragging_ = false;
            pressed_ = -1;
        }
    }

    // Momentum after a fling, or easing toward a D-pad target.
    if (!dragging_) {
        if (animating_) {
            scroll_ += (target_ - scroll_) * std::min(1.0f, dt * 14.0f);
            if (fabsf(target_ - scroll_) < 0.5f) { scroll_ = target_; animating_ = false; }
        } else if (fabsf(velocity_) > 5.0f) {
            scroll_ += velocity_ * dt;
            velocity_ *= powf(0.04f, dt);   // friction
            if (scroll_ < 0 || scroll_ > maxScroll()) velocity_ = 0;
            scroll_ = std::clamp(scroll_, 0.0f, maxScroll());
        }
    }
    return activated;
}

void ListView::draw(Gfx& g, const DrawRow& drawRow) const
{
    if (count_ == 0) return;
    g.clip(x_, y_, w_, h_);
    int first = std::max(0, (int)(scroll_ / rowH_));
    int last = std::min(count_ - 1, (int)((scroll_ + h_) / rowH_));
    for (int i = first; i <= last; i++) {
        float ry = y_ + i * rowH_ - scroll_;
        drawRow(g, i, x_, ry, w_, rowH_, i == selected_);
    }
    g.unclip();

    // Scroll bar, only when the content overflows.
    float total = count_ * rowH_;
    if (total > h_ + 1) {
        float barH = std::max(16.0f, h_ * h_ / total);
        float barY = y_ + (h_ - barH) * (scroll_ / maxScroll());
        g.roundRect(x_ + w_ - 4, barY, 3, barH, 1.5f, theme::inkA(0x40));
    }
}
