#pragma once
// Vertical scroll wheel for picking a value (hours, minutes, ...).
// Drag or flick to spin, tap above/below the center to step, or use the
// D-pad when focused. Values may wrap around (e.g. minutes 59 -> 00).

#include <functional>

struct Input;
class Gfx;

class Wheel {
public:
    using Label = std::function<void(int value, char* out, int n)>;

    void setBounds(float x, float y, float w, float h) { x_ = x; y_ = y; w_ = w; h_ = h; }
    void setRange(int count, bool wrap) { count_ = count; wrap_ = wrap; }
    void setValue(int v);
    int value() const;

    // Returns true when the value changed this frame.
    bool update(const Input& in, float dt, bool focused);
    void draw(Gfx& g, const Label& label, bool focused, unsigned accent) const;
    bool contains(int px, int py) const { return px >= x_ && px < x_ + w_ && py >= y_ && py < y_ + h_; }

private:
    int norm(int v) const;

    float x_ = 0, y_ = 0, w_ = 60, h_ = 150;
    float itemH_ = 30;
    int count_ = 60;
    bool wrap_ = true;
    float pos_ = 0;          // fractional value index under the center line
    float target_ = 0;
    float velocity_ = 0;
    bool dragging_ = false;
    int lastY_ = 0;
};
