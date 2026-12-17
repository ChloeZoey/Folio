#pragma once
// Stand-in for apps that haven't been built yet: shows what's planned.

#include "apps/AppRegistry.hpp"
#include "core/Scene.hpp"

class PlaceholderScene : public Scene {
public:
    explicit PlaceholderScene(const AppInfo& info) : info_(info) {}

    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return info_.name; }

private:
    const AppInfo& info_;
    bool backHeld_ = false;
};
