#pragma once
// "Today at a glance" for the home screen's top screen: the next alarm, a
// running timer or focus session, today's events, to-dos due, what's left of
// the month's budget, habits, a near countdown and the journal. Only things
// with something to say get a row; the most important few are shown.
//
// Cheap to draw: the rows are built from the in-memory stores only when asked
// (entering the launcher, coming back from an app) and when the minute
// changes, one store per frame so a first load never stalls a frame for
// long. Running timers are the only text formatted every frame. Encrypted
// data is left alone while it is locked. Pure logic: apps/GlanceMath.
#include <string>
#include <vector>

#include "apps/GlanceMath.hpp"

class Gfx;

class Glance {
public:
    // Rebuild soon (the data may have changed).
    void invalidate() { dirty_ = true; }
    // Every frame: notices the minute changing and does one step of a rebuild.
    void update();
    bool ready() const { return ready_; }
    int count() const { return (int)rows_.size(); }
    static constexpr int kMaxRows = 4;

    // The rows in a box (no panel), each rowH tall, starting at y.
    void draw(Gfx& g, float x, float y, float w, float rowH);

private:
    struct Shown {
        glance::Row row;
        int app = -1;   // catalog index, for the icon
        // Fitted to the width last drawn at (so a long title isn't
        // measured again every frame).
        float fitW = -1;
        std::string text, detail;
    };
    void step();
    void fit(Gfx& g, Shown& s, float w);

    std::vector<Shown> rows_;
    std::vector<glance::Row> pending_;
    bool dirty_ = true;
    bool ready_ = false;
    int stage_ = 0;        // 0 = idle, else the next store to look at
    int minuteKey_ = -1;
    int frames_ = 0;
    bool privateOk_ = false;
};
