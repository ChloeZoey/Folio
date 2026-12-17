#pragma once
// Habits: a daily habit tracker. Each row on the touch screen has a big check
// for today and a smaller one for yesterday (for when you forgot to log it);
// the top screen shows the selected habit's streaks, how often it was done
// lately, and a month heat map that L/R (or the Circle Pad) page through.

#include <cstdint>

#include "core/Scene.hpp"
#include "ui/ListView.hpp"
#include "ui/Widgets.hpp"

uint32_t habitColor(int index);
constexpr int kHabitColors = 8;

class HabitsScene : public Scene {
public:
    HabitsScene();
    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return "Habits"; }
    void onResume(App& app) override { (void)app; list_.setCount(count()); }
    void startNew(App& app) { newHabit(app); }   // launcher quick action

private:
    static int count();
    void toggle(int index, long day);
    void menu(App& app, int index);   // Y or long press
    void move(int index, int by);     // reorder
    void newHabit(App& app);

    ListView list_;
    long today_ = 0;     // day number; moves on at midnight
    int month_ = 0;      // heat map: months back from this one (0 = this month)
    int held_ = -1;
    BackButton back_;   // touch twin of B
};

class HabitEditScene : public Scene {
public:
    HabitEditScene(int id, bool isNew);
    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return isNew_ ? "New Habit" : "Edit Habit"; }
    bool usesFocus() const override { return true; }

private:
    void close(App& app);
    void editName(App& app);
    int id_;
    bool isNew_;
    bool asked_ = false;     // a new habit opens the name editor first
    bool abandon_ = false;   // ...and cancelling that discards it
    int held_ = -1;
};
