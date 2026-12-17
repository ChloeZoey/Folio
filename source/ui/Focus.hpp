#pragma once
// Button control for touch screens. Widgets drawn on the bottom screen
// (buttons, chips, segments, keys) record where they are; on scenes that
// opt in (Scene::usesFocus), the D-pad moves a highlight between them and A
// taps the highlighted one: the scene sees an ordinary tap at its center, so
// every touch control works from the buttons with no extra code. Touching
// the screen hides the highlight again.

#include <vector>

struct Input;
class Gfx;

namespace focus {

// Called by widgets while drawing. Only recorded while recording is on (the
// App turns it on for the top scene's bottom screen).
void add(float x, float y, float w, float h);

// --- used by App ------------------------------------------------------
void beginRecording();
void endRecording();
// Consumes D-pad/A as focus moves/taps; returns the input the scene sees.
Input filter(const Input& in, bool enabled);
void draw(Gfx& g);      // the highlight, after the scene
void reset();           // when the top scene changes

} // namespace focus
