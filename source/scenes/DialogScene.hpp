#pragma once
// Modal confirmation sheet that slides up over the current scene.
//   app.push(std::make_unique<DialogScene>("Delete note?", "This can't be undone.",
//            "Delete", "Cancel", [](App& app, bool ok) { ... }, true));

#include <functional>
#include <string>

#include "core/Scene.hpp"

class DialogScene : public Scene {
public:
    using Callback = std::function<void(App& app, bool confirmed)>;

    // cancelLabel may be nullptr for a single-button notice.
    DialogScene(std::string title, std::string message, const char* confirmLabel,
                const char* cancelLabel, Callback onClose, bool destructive = false);

    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return title_.c_str(); }
    bool isOverlay() const override { return true; }

private:
    void close(App& app, bool confirmed);

    std::string title_, message_, confirm_, cancel_;
    bool hasCancel_;
    Callback onClose_;
    bool destructive_;
    bool closed_ = false;
    int held_ = -1;
};
