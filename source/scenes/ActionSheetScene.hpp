#pragma once
// A slide-up list of choices ("Pin", "Move to...", "Delete").
//   app.push(std::make_unique<ActionSheetScene>("Note", std::vector<std::string>{"Pin", "Delete"},
//            [](App& app, int choice) { ... }));   // choice -1 = cancelled
// Options starting with '!' are drawn as destructive (red); the '!' is hidden.
// Long titles and options are trimmed with an ellipsis; with many options the
// rows get shorter so the whole list fits on the screen.

#include <functional>
#include <string>
#include <vector>

#include "core/Scene.hpp"

class ActionSheetScene : public Scene {
public:
    using Callback = std::function<void(App& app, int choice)>;
    ActionSheetScene(std::string title, std::vector<std::string> options, Callback onPick);
    // A list of choices with `current` ticked (a check at the right edge) and
    // highlighted (Settings options).
    ActionSheetScene(std::string title, std::vector<std::string> options, int current, Callback onPick);

    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx&) override {}
    void drawBottom(Gfx& g) override;
    const char* title() const override { return title_.c_str(); }
    bool isOverlay() const override { return true; }

private:
    void close(App& app, int choice);
    float rowY(int i) const;
    float rowH() const;

    std::string title_;
    std::vector<std::string> options_;
    Callback onPick_;
    int current_ = -1;   // ticked option, or -1
    int selected_ = 0;
    int held_ = -1;
    bool closed_ = false;
};
