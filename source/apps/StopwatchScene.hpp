#pragma once
// Stopwatch: hundredths readout and lap list on top, two big buttons below.
// A or R: start/stop.  X or L: lap (running) / reset (stopped).
// D-pad or Circle Pad: scroll the laps.

#include "core/Scene.hpp"
#include "ui/Widgets.hpp"
#include "ui/ListView.hpp"

class StopwatchScene : public Scene {
public:
    StopwatchScene();

    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return "Stopwatch"; }

private:
    void startStop();
    void lapReset();

    ListView laps_;   // top-screen list: D-pad steps, Circle Pad scrolls
    int held_ = -1;
    BackButton back_;   // touch twin of B
};
