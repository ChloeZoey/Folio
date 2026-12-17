#pragma once
// Pick a city from the built-in catalog: either to set the console's own
// time zone (needed for world clocks) or to add a world clock.

#include "core/Scene.hpp"
#include "ui/Widgets.hpp"
#include "ui/ListView.hpp"

class ZonePickerScene : public Scene {
public:
    enum Mode { HomeZone, AddCity };
    explicit ZonePickerScene(Mode mode);

    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return mode_ == HomeZone ? "Your Time Zone" : "Add City"; }

private:
    void choose(App& app, int index);

    Mode mode_;
    ListView list_;
    bool dst_ = false;
    bool dstHeld_ = false;
    BackButton back_;   // touch twin of B
};
