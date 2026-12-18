#pragma once
// Settings > About > Open-source credits: the software and data built into
// Folio (core/Credits.hpp). The list is on the touch screen; the top screen
// shows the selected entry and its full license, scrolled with the Circle Pad.

#include <string>

#include "core/Scene.hpp"
#include "ui/ListView.hpp"
#include "ui/TopScroll.hpp"
#include "ui/Widgets.hpp"

class CreditsScene : public Scene {
public:
    CreditsScene();
    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return "Credits"; }
    void selectLast();       // debug: show the last entry
    void selectNamed(const char* prefix);   // debug: the first entry whose name starts so

private:
    void loadLicense();

    ListView list_;
    BackButton back_;
    TopScroll scroll_;
    int loaded_ = -1;        // entry whose license text is in text_
    std::string text_;
};
