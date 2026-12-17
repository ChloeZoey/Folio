#pragma once
// Home screen: big clock on top, touch app grid and dock on the bottom.

#include "core/Scene.hpp"

class LauncherScene : public Scene {
public:
    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    bool handlesStart() const override { return true; }
    const char* title() const override { return "PocketOS"; }

private:
    void open(App& app, int index);
    int cellAt(int x, int y) const;
    int pageCount() const;
    void goToPage(int page, bool keepSlot);


    int selected_ = 0;
    bool exitHeld_ = false;
    int pressedCell_ = -1;   // tile under a held stylus, for the press-in look
    bool findHeld_ = false;
    bool lockHeld_ = false;
    float t_ = 0.0f;
    int page_ = 0;            // page the grid rests on
    float scroll_ = 0.0f;     // drawn offset in pixels (animates toward page_ * width)
    bool swiping_ = false;
    bool started_ = false;    // the current drag started on the grid and is paging
};
