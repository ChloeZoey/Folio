#pragma once
// Owns the main loop, the scene stack, and per-frame rendering.

#include <memory>
#include <string>
#include <vector>

#include <citro2d.h>

#include "core/Input.hpp"
#include "core/Scene.hpp"
#include "core/SystemStatus.hpp"
#include "ui/Gfx.hpp"

class App {
public:
    bool init();
    void run();
    void fini();

    // Scene stack changes are deferred until the end of the current update,
    // then animated with a short zoom/fade transition.
    void push(std::unique_ptr<Scene> scene);
    void pop();
    void quit() { running_ = false; }

    // Brief message at the bottom of the touch screen.
    void toast(const char* message);

    const SystemStatus& status() const { return status_; }
    float time() const { return time_; }   // seconds since launch, for animation

private:
    void update(float dt);
    void applyPending();
    void render();
    void drawScreen(bool top);
    void drawScene(Scene& scene, bool top);

    struct Transition {
        bool active = false;
        bool isPop = false;
        float t = 0.0f;                   // 0..1
        Scene* from = nullptr;
        std::unique_ptr<Scene> leaving;   // popped scene kept alive until faded out
    };

    C3D_RenderTarget* topLeft_ = nullptr;
    C3D_RenderTarget* topRight_ = nullptr;
    C3D_RenderTarget* bottom_ = nullptr;

    Gfx gfx_;
    Input input_;
    SystemStatus status_;

    std::vector<std::unique_ptr<Scene>> stack_;
    std::unique_ptr<Scene> pendingPush_;
    bool pendingPop_ = false;
    Transition tr_;

    std::string toast_;
    float toastTime_ = 0.0f;

    bool running_ = true;
    bool romfsOk_ = false;
    float time_ = 0.0f;
};
