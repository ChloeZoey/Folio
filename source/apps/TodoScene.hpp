#pragma once
// To-Do app: tasks grouped Today / Upcoming / Someday / Done.
// Tap a checkbox to complete, tap a task to edit, "+ New task" quick-adds.
// The D-pad moves through the list, the Circle Pad scrolls the task on top.

#include "core/Scene.hpp"
#include "ui/Widgets.hpp"
#include "ui/ListView.hpp"
#include "ui/TopScroll.hpp"

#include <vector>

class TodoScene : public Scene {
public:
    TodoScene();
    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return "To-Do"; }
    void onResume(App& app) override { (void)app; refresh(); }

    // Opens the editor for a new task (X); also used by the quick menu.
    void quickAdd(App& app);
    void showTab(int tab) { tab_ = tab; refresh(); }   // launcher quick action (1 = Upcoming)

private:
    void refresh();
    void taskMenu(App& app, int taskIndex);   // Y or long press
    void toggle(int taskIndex);
    int selectedTask() const;   // index into todos::all(), or -1

    int tab_ = 0;
    std::vector<int> rows_;     // indices of tasks in the current tab
    ListView list_;
    TopScroll detail_;          // the selected task on top
    int held_ = -1;
    float flash_ = 0;           // checkmark celebration
    BackButton back_;   // touch twin of B
};

class TaskEditScene : public Scene {
public:
    explicit TaskEditScene(int taskId);
    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return "Edit Task"; }
    bool usesFocus() const override { return true; }

private:
    int id_;
    int held_ = -1;
    TopScroll notes_;   // Circle Pad scrolls long notes
};
