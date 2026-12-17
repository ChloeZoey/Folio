#pragma once
// Find: one search box over tasks, contacts, notes, calendar events,
// countdowns and habits. Tap selects a result (shown on top), double tap or
// A opens it, hold for a small menu; X or Y searches again.

#include <string>
#include <vector>

#include "core/Scene.hpp"
#include "ui/Widgets.hpp"
#include "ui/ListView.hpp"

class FindScene : public Scene {
public:
    FindScene();
    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return "Find"; }
    void onResume(App& app) override { (void)app; search(); }

private:
    enum Kind { TaskHit, ContactHit, NoteHit, EventHit, CountdownHit, HabitHit, JournalHit, kKinds };
    struct Hit { Kind kind; int id; std::string title; std::string snippet; };

    void ask(App& app);
    void search();
    void open(App& app, const Hit& hit);

    std::string query_;
    std::vector<Hit> hits_;
    ListView list_;
    bool asked_ = false;
    int held_ = -1;
    BackButton back_;   // touch twin of B
};
