#pragma once
// Vertically scrolling list with fixed-height rows.
//  - Touch: drag to scroll with momentum, tap to pick a row. With
//    setSelectFirst(true), a tap only selects (the top screen shows details)
//    and a double tap picks; a long press is reported by longPressed().
//  - D-pad / Circle Pad: move the selection; the view follows smoothly.
//    With setDpadOnly(true) only the D-pad does, leaving the Circle Pad for
//    scrolling the top screen (see ui/TopScroll.hpp) or for scrollBy().
// Works on either screen (touch is ignored for lists on the top screen).

#include <functional>

struct Input;
class Gfx;

class ListView {
public:
    enum Flags { kTouch = 1, kDpad = 2, kBoth = 3 };

    using DrawRow = std::function<void(Gfx& g, int index, float x, float y, float w, float h, bool selected)>;

    void setBounds(float x, float y, float w, float h) { x_ = x; y_ = y; w_ = w; h_ = h; }
    void setRowHeight(float h) { rowH_ = h; }
    void setCount(int count);
    int count() const { return count_; }

    int selected() const { return selected_; }
    void setSelected(int index, bool scrollTo = true);

    void setSelectFirst(bool on) { selectFirst_ = on; }
    void setDpadOnly(bool on) { dpadOnly_ = on; }

    // Scrolls the view by dy pixels (e.g. TopScroll::stickSpeed() * dt for a
    // list on the top screen); the selection moves along to stay in view.
    void scrollBy(float dy);

    // Returns the index of a row tapped this frame (or chosen with A), else -1.
    int update(const Input& in, float dt, int flags = kBoth, bool aActivates = true);

    // Draws the visible rows clipped to the list bounds, plus a scroll bar.
    void draw(Gfx& g, const DrawRow& drawRow) const;

    // Row index under a screen point, or -1.
    int rowAt(float px, float py) const;
    bool dragging() const { return dragging_; }
    int pressedRow() const { return pressed_; }
    // Row long-pressed this frame (it is also selected), else -1.
    int longPressed() const { return longPressed_; }

private:
    float maxScroll() const;
    void ensureVisible(int index);

    float x_ = 0, y_ = 0, w_ = 0, h_ = 0;
    float rowH_ = 32;
    int count_ = 0;
    int selected_ = 0;
    float scroll_ = 0, target_ = 0, velocity_ = 0;
    bool animating_ = false;
    bool dragging_ = false;
    int lastTouchY_ = 0;
    int pressed_ = -1;
    bool selectFirst_ = false;
    bool dpadOnly_ = false;
    int longPressed_ = -1;
    int lastTapRow_ = -1;
    unsigned long long lastTapMs_ = 0;
};
