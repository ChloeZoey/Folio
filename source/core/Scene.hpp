#pragma once
// A screen of the app: the launcher, an individual app, a dialog, etc.
// Scenes live on App's stack; only the top one receives input.

class App;
class Gfx;
struct Input;

class Scene {
public:
    virtual ~Scene() = default;

    virtual void update(App& app, const Input& in, float dt) = 0;

    // Called once per eye when 3D is on; use Gfx::setDepth for stereo layers.
    virtual void drawTop(Gfx& g) = 0;
    virtual void drawBottom(Gfx& g) = 0;

    // Shown on the left of the status bar.
    virtual const char* title() const = 0;

    // Overlays (dialogs, sheets, the keyboard) draw on top of the scene
    // below them, which stays visible but dimmed and receives no input.
    virtual bool isOverlay() const { return false; }

    // START returns to the launcher unless the scene uses START itself.
    virtual bool handlesStart() const { return false; }

    // Full-screen scenes (nightstand, lock screen) can hide the status bar.
    virtual bool showsStatusBar() const { return true; }

    // Called when the scene becomes the top of the stack again after a
    // scene above it was popped (e.g. to reload data an editor changed).
    virtual void onResume(App& app) { (void)app; }

    // D-pad moves a highlight between the bottom screen's buttons and A taps
    // it (see ui/Focus.hpp). For scenes that don't use the D-pad themselves.
    virtual bool usesFocus() const { return false; }

    // Screens at their lowest brightness while this scene is on top (nightstand).
    virtual bool dimsScreens() const { return false; }

    // A QR code on the top screen for another device's camera: 3D off and
    // the screens at their brightest while this scene is on top.
    virtual bool showsCodeToScan() const { return false; }

    // Called every frame before the screens are drawn, for scenes that paint
    // into their own render targets (e.g. the scribble canvas).
    virtual void drawOffscreen(Gfx& g) { (void)g; }
};
