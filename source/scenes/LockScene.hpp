#pragma once
// Lock screen with a PIN pad or 3x3 pattern grid on the touch screen.
//   Unlock: can't be dismissed; pops itself when the right secret is entered.
//   Verify: asks for the current secret before a sensitive change (B cancels).
//   Setup:  enter a new secret twice; the callback receives it.

#include <functional>
#include <string>
#include <vector>

#include "core/Lock.hpp"
#include "core/Scene.hpp"

class LockScene : public Scene {
public:
    enum Mode { Unlock, Verify, Setup };
    using Callback = std::function<void(App& app, bool ok, const std::string& secret)>;

    LockScene(Mode mode, lock::Type type, std::string purpose = "", Callback onDone = nullptr);
    ~LockScene() override;

    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return mode_ == Unlock ? "Locked" : "Security"; }
    bool usesFocus() const override { return type_ == lock::Type::Pin; }
    bool handlesStart() const override { return true; }

private:
    void submit(App& app);
    void finish(App& app, bool ok, const std::string& secret);
    void fail(const char* message);
    void updatePin(App& app, const Input& in);
    void updatePattern(App& app, const Input& in);
    void addDot(int d);
    std::string patternString() const;
    const char* prompt() const;

    Mode mode_;
    lock::Type type_;
    std::string purpose_;
    Callback onDone_;

    std::string entry_;             // PIN digits
    std::vector<int> dots_;         // pattern
    std::string first_;             // Setup: first entry, awaiting confirmation
    std::string message_;
    float shake_ = 0;
    int checking_ = 0;              // frames until the (slow) check runs
    int heldKey_ = -1;
    bool done_ = false;
    bool tracing_ = false;
    float fingerX_ = 0, fingerY_ = 0;
};
