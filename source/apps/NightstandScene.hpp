#pragma once
// Bedside mode: a dim clock on the top screen, the bottom backlight off,
// and sleep disabled so alarms can ring even with the lid closed.
// Hold A, B, X or Y for a couple of seconds to exit: the touch screen,
// shoulders, D-Pad, START and SELECT are ignored, so a bump in the night
// doesn't leave it.

#include "core/Scene.hpp"

class NightstandScene : public Scene {
public:
    NightstandScene();
    ~NightstandScene() override;

    void update(App& app, const Input& in, float dt) override;
    bool dimsScreens() const override { return true; }
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    bool handlesStart() const override { return true; }
    const char* title() const override { return "Nightstand"; }
    void onResume(App& app) override;
    bool showsStatusBar() const override { return false; }

private:
    float t_ = 0;
    float graceSec_ = 0.6f;   // ignore the input that opened this scene
    float holdSec_ = 0;       // how long a face button has been held
    bool armed_ = false;      // all face buttons were up since opening (or since the last exit try)
};
