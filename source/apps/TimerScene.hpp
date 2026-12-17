#pragma once
// Timer app: several countdown timers that keep running in the background.
// "New" tab: number pad + presets.  "Timers" tab: control running timers.

#include <string>

#include "core/Scene.hpp"
#include "ui/Widgets.hpp"
#include "ui/ListView.hpp"

class TimerScene : public Scene {
public:
    TimerScene();

    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return "Timer"; }
    bool usesFocus() const override { return tab_ == 0; }   // the keypad; the timer list uses the D-pad
    void onResume(App& app) override;

private:
    long long entryMs() const;
    void start(App& app, long long ms, const char* label);
    void updateNew(App& app, const Input& in);
    void updateTimers(App& app, const Input& in, float dt);
    void drawNew(Gfx& g);
    void drawTimers(Gfx& g);

    int tab_ = 0;            // 0 new, 1 timers
    std::string digits_;     // up to 6 digits, read as HHMMSS from the right
    ListView list_;
    int held_ = -1;          // id of the pressed control
    float t_ = 0;
    BackButton back_;   // touch twin of B
};
