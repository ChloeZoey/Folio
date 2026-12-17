#pragma once
// Full-screen "ringing" alert for alarms and finished timers.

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

    Ring ring_;
    float t_ = 0;
    bool done_ = false;
    int held_ = -1;
};
