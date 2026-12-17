#pragma once
// Circle Pad scrolling for content on the top screen, which can't be
// touched: a long note, a contact card, a day's schedule. The further the
// stick is pushed (past a small dead zone), the faster the view moves.
//
//   update(dt)                      in Scene::update
//   float y = begin(g, x, y, w, h)  in drawTop: clips to the view and returns
//   y = text(g, ..., y, ...)        where the content starts (scrolled); draw
//   end(g, y)                       the content from there, then end() with
//                                   its bottom: records the content height
//                                   and draws a slim scroll bar if it overflows.
//
// Scenes using it should move their bottom-screen list with the D-pad only
// (ListView::setDpadOnly), since KEY_UP/KEY_DOWN include the Circle Pad.

#include <string>

#include <3ds/types.h>

#include "ui/TextLayout.hpp"

class Gfx;

class TopScroll {
public:
    // Circle Pad scroll speed in pixels per second (+ = toward the end),
    // 0 inside the dead zone.
    static float stickSpeed();

    // Scrolls with the Circle Pad within the extent measured by the last end().
    void update(float dt);
    void reset() { offset_ = 0; }
    // Back to the top when `key` (e.g. the selected item's id) changes.
    // Returns true if it changed.
    bool follow(long long key);
    // Scrolls just enough to show content between top and bottom (offsets
    // from the start of the content), at the next begin().
    void show(float top, float bottom);
    float offset() const { return offset_; }

    // --- drawing (top screen) -------------------------------------------
    float begin(Gfx& g, float x, float y, float w, float h);
    // Word-wrapped text (newlines kept) at y; draws only the lines in view
    // and returns the y below the last line.
    float text(Gfx& g, const std::string& s, float x, float y, float width, float scale, u32 color);
    // True if a band of content at y (screen) of height h is in view.
    bool visible(float y, float h) const { return y + h > viewY_ && y < viewY_ + viewH_; }
    // A narrower clip within the view (it nests inside the view's clip);
    // unclip() returns to the view's.
    void clip(Gfx& g, float x, float y, float w, float h) const;
    void unclip(Gfx& g) const;
    void end(Gfx& g, float contentBottom);

    // A slim bar at the right edge of a view, for content taller than it.
    static void drawBar(Gfx& g, float right, float y, float h, float contentH, float offset);

private:
    float maxOffset() const { return contentH_ > viewH_ ? contentH_ - viewH_ : 0; }

    float offset_ = 0;
    float contentH_ = 0;
    float viewX_ = 0, viewY_ = 0, viewW_ = 0, viewH_ = 0;
    long long key_ = 0;
    bool hasKey_ = false;
    bool pending_ = false;       // a show() waiting for begin()
    float showTop_ = 0, showBottom_ = 0;
    TextLayout layout_;
};
