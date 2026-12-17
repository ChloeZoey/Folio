#pragma once
// Button control for touch screens. Widgets drawn on the bottom screen
// (buttons, chips, segments, keys) record where they are; on scenes that
// opt in (Scene::usesFocus), the D-pad moves a highlight between them and A
// taps the highlighted one: the scene sees an ordinary tap at its center, so
// every touch control works from the buttons with no extra code. Touching
// the screen hides the highlight again.

#include <3ds/types.h>
#include <vector>

struct Input;
class Gfx;

namespace focus {

struct Rect { float x, y, w, h; };

// A highlight over a set of controls. The App runs one on the D-pad for
// scenes that opt in; a scene that needs the D-pad itself can run its own on
// other keys (the text editor uses the Circle Pad).
class Navigator {
public:
    // The controls (each frame before filter(), e.g. from recorded()).
    void setRects(const std::vector<Rect>& rects);
    // Consumes `dirs` as moves and A as a tap on the highlighted control;
    // returns the input the scene sees.
    Input filter(const Input& in, bool enabled, u32 dirs);
    void draw(Gfx& g) const;   // the highlight, after the scene
    void reset();
    bool visible() const { return visible_; }

private:
    int nearestTo(float x, float y) const;
    int step(int from, int dx, int dy) const;

    std::vector<Rect> rects_;
    bool visible_ = false;
    int index_ = -1;
    float lastX_ = 160, lastY_ = 120;   // keeps the highlight in place when the layout changes
};

// Called by widgets while drawing. Only recorded while recording is on (the
// App turns it on for the top scene's bottom screen).
void add(float x, float y, float w, float h);
// The top scene's controls as drawn last frame.
const std::vector<Rect>& recorded();

// --- used by App ------------------------------------------------------
void beginRecording();
void endRecording();
// Consumes D-pad/A as focus moves/taps; returns the input the scene sees.
Input filter(const Input& in, bool enabled);
void draw(Gfx& g);      // the highlight, after the scene
void reset();           // when the top scene changes

} // namespace focus
