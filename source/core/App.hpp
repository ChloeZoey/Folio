#pragma once
// Owns the main loop, the scene stack, and per-frame rendering.

#include <deque>
#include <memory>
#include <string>
#include <vector>

#include <3ds.h>
#include <citro2d.h>

#include "core/Busy.hpp"
#include "core/Input.hpp"
#include "core/Scene.hpp"
#include "core/SystemStatus.hpp"
#include "ui/Gfx.hpp"
#include "ui/RadialMenu.hpp"

class App {
public:
    bool init();
    void run();
    void fini();

    // Scene changes are queued and applied one at a time between frames, each
    // with a short transition (zoom/fade for scenes, slide-up for overlays).
    void push(std::unique_ptr<Scene> scene);
    void pop();
    void goHome();   // back to the launcher (START)
    void quit() { running_ = false; }

    // Brief message at the bottom of the touch screen. A long one wraps onto
    // more lines (up to three) and stays up longer.
    void toast(const char* message);

    // Runs slow work on a worker thread and returns when it's done. Meanwhile
    // a popup with `title` (and a progress bar once the work reports any)
    // animates on both screens; it only appears if the work takes over
    // ~150 ms. Scenes neither update nor draw until it returns, so the work
    // may change any data. Call from a scene's update or a callback, not
    // while drawing. busy::run does the same without an App at hand.
    void runBusy(const char* title, const busy::Work& work);

    // Shows the lock screen (if a lock is set and it isn't already up).
    void lockNow();

    const SystemStatus& status() const { return status_; }
    Gfx& gfx() { return gfx_; }   // for text measuring outside of drawing
    float time() const { return time_; }   // seconds since launch, for animation
    size_t depth() const { return stack_.size(); }

private:
    struct Op {
        std::unique_ptr<Scene> scene;   // null = pop
    };

    struct Transition {
        bool active = false;
        bool isPop = false;
        bool overlay = false;             // moving scene is an overlay (slide, no zoom)
        float t = 0.0f;                   // 0..1
        Scene* from = nullptr;
        std::unique_ptr<Scene> leaving;   // popped scene kept alive until animated out
    };

    static void aptCallback(APT_HookType hook, void* param);
    void update(float dt);
    void startNextOp();
    void render();
    void drawScreen(bool top);
    void drawScene(Scene& scene, bool top);
    void drawLayer(size_t index, bool top);   // scene + whatever it overlays
    void drawDim(float amount);
    void drawBusy();

    C3D_RenderTarget* topLeft_ = nullptr;
    C3D_RenderTarget* topRight_ = nullptr;
    C3D_RenderTarget* bottom_ = nullptr;

    Gfx gfx_;
    Input input_;
    SystemStatus status_;

    std::vector<std::unique_ptr<Scene>> stack_;
    std::deque<Op> ops_;
    Transition tr_;

    RadialMenu radial_;   // C-stick quick menu (New 3DS)

    std::string toastMsg_;
    std::vector<std::string> toastLines_;   // toastMsg_ wrapped to the screen (when first drawn)
    bool toastWrapped_ = false;
    float toastTime_ = 0.0f;
    LightLock toastLock_;
    void wrapToast();
    void drawToast();

    struct Busy {
        bool active = false;   // the popup is up (scenes are frozen)
        const char* title = "";
        float shown = 0.0f;    // seconds since it appeared
        float bar = -1.0f;     // shown fraction, easing toward the reported one; < 0: none reported
    };
    Busy busy_;
    bool working_ = false;     // runBusy is running (busy work may call it again)
    bool rendering_ = false;
    bool popupOnScreen_ = false;   // the last frame drawn was the busy popup

    aptHookCookie aptHook_;
    u64 awayStartMs_ = 0;        // when the console slept / went to HOME
    bool backFromAway_ = false;
    bool slept_ = false;         // ...and it was sleep (the lid closed), not HOME
    bool lidWasOpen_ = true;

    bool running_ = true;
    bool flat_ = false;          // 3D switched off for a scene showing a QR code
    Scene* focusScene_ = nullptr;   // top scene the D-pad focus belongs to
    bool romfsOk_ = false;
    float time_ = 0.0f;
};
