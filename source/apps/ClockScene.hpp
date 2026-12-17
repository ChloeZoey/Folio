#pragma once
// Clock app: big clock + next alarm + world clocks on top;
// alarm list / world clock list on the touch screen.

#include "core/Scene.hpp"
#include "ui/Widgets.hpp"
#include "ui/ListView.hpp"

class ClockScene : public Scene {
public:
    ClockScene();

    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return "Clock"; }
    void onResume(App& app) override;

    // Launcher quick actions.
    void showTab(int tab) { tab_ = tab; }        // 0 alarms, 1 world
    void newAlarm(App& app) { tab_ = 0; addItem(app); }

private:
    void refresh();
    void addItem(App& app);
    void alarmMenu(App& app, int index);   // Y or long press
    void drawAlarms(Gfx& g);
    void drawWorld(Gfx& g);

    int tab_ = 0;   // 0 alarms, 1 world
    ListView alarmList_, cityList_;
    int held_ = -1;   // 0 add button, 1 nightstand, 2 zone chip
    BackButton back_;   // touch twin of B
};
