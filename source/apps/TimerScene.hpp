#pragma once
// Timer app: several countdown timers that keep running in the background.
// "New" tab: number pad + presets, and a clock-face dial on the top screen
// set with the Circle Pad.  "Timers" tab: control running timers.  "Focus"
// tab: the Pomodoro cycle (work / short break / long break, see Pomodoro.hpp),
// which runs in Services like the timers.

#include <string>

#include "core/Scene.hpp"
#include "ui/Widgets.hpp"
#include "ui/ListView.hpp"
#include "ui/StickPad.hpp"

class TimerScene : public Scene {
public:
    TimerScene();

    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return "Timer"; }
    // The keypad and the Focus tab's controls; the timer list uses the D-pad itself.
    bool usesFocus() const override { return tab_ != 1 && !(tab_ == 0 && stick_.on()); }
    void onResume(App& app) override;

    // Launcher quick actions: open on a tab (0 new, 1 timers, 2 focus).
    void showTab(int tab) { tab_ = tab; dialEngaged_ = false; dialWaitCenter_ = true; }

private:
    long long entryMs() const;
    void start(App& app, long long ms, const char* label);
    void updateNew(App& app, const Input& in);
    void updateTimers(App& app, const Input& in, float dt);
    void switchTab(int tab);   // with the tab-switch sound, dropping any half-done dial or reset state
    enum class TimerAction { Toggle, PlusMinute, Reset };
    void timerAction(int id, TimerAction act);
    void timerMenu(App& app, int index);      // Y, long press or double tap on the Timers tab
    void confirmDelete(App& app, int id);
    void drawNew(Gfx& g);
    void drawTimers(Gfx& g);
    void updateDial(float dt);
    void drawDial(Gfx& g);
    void updateFocus(App& app, const Input& in, float dt);
    void drawFocusTop(Gfx& g);
    void drawFocus(Gfx& g);
    // The entry as hours/minutes/seconds (each 0..99, as typed) and back.
    void entryUnits(int u[3]) const;
    void setEntryUnits(const int u[3]);
    float dialTargetAngle() const;

    int tab_ = 0;            // 0 new, 1 timers, 2 focus
    std::string digits_;     // up to 6 digits, read as HHMMSS from the right
    ListView list_;
    int held_ = -1;          // id of the pressed control
    float t_ = 0;
    BackButton back_;   // touch twin of B

    // Circle Pad dial: point to pick the active unit's value, let go to move on.
    int dialUnit_ = 1;           // 0 hours, 1 minutes, 2 seconds
    bool dialEngaged_ = false;   // pad pushed past the dead zone
    bool dialWaitCenter_ = true; // ignore the pad until it's centered (after switching tabs)
    float dialAngle_ = 0;        // needle, drawn (radians clockwise from 12)
    float dialPush_ = 0;         // 0..1, eased: how far the knob is pushed out
    float dialSwitch_ = 0;       // 1 just after the unit changed, decays
    int dialKept_ = -1;          // the value before the latest change (undone if it was the spring-back)
    float dialChangedAt_ = -1;   // when the value last changed
    float lastTick_ = -1;

    float resetArm_ = 0;     // Focus tab: seconds left to confirm Reset
    void typeKey(int key);         // a keypad key (0-11) pressed
    StickPad stick_;               // Circle Pad typing on the New tab (SELECT)
    bool stickHeld_ = false;
};
