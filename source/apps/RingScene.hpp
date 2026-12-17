#pragma once
// Full-screen "ringing" alert for alarms, finished timers and the end of a
// focus (Pomodoro) phase. A focus ring whose next phase already started
// rings briefly and closes itself; otherwise it offers to start that phase.

#include "apps/Services.hpp"
#include "core/Scene.hpp"

class RingScene : public Scene {
public:
    explicit RingScene(Ring ring);
    ~RingScene() override;

    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    bool handlesStart() const override { return true; }
    const char* title() const override { return ring_.title.c_str(); }
    bool isOverlay() const override { return true; }

private:
    void dismiss(App& app, bool snooze);
    void startNextPhase(App& app);
    bool briefRing() const { return ring_.kind == Ring::FocusRing && ring_.autoStarted; }

    Ring ring_;
    float t_ = 0;
    bool done_ = false;
    int held_ = -1;
};
