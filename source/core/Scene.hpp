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
};
