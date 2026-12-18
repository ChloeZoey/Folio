#pragma once
// Lock screen with a PIN pad, 3x3 pattern grid or full keyboard (password)
// on the touch screen.
//   Unlock: can't be dismissed; pops itself when the right secret is entered.
//   Verify: asks for the current secret before a sensitive change (B cancels).
//   Setup:  enter a new secret twice; the callback receives it.

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "core/Lock.hpp"
#include "core/Scene.hpp"
#include "core/SecureMem.hpp"

class InputMethod;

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
    bool usesFocus() const override { return type_ != lock::Type::Pattern; }
    bool handlesStart() const override { return true; }

private:
    void submit(App& app);
    void finish(App& app, bool ok, const std::string& secret);
    void fail(const char* message);
    void updatePin(App& app, const Input& in);
    void updatePattern(App& app, const Input& in);
    void updatePassword(App& app, const Input& in, float dt);
    void drawPassword(Gfx& g, float sx);
    SecureString currentSecret() const;
    void addDot(int d);
    SecureString patternString() const;
    void clearEntry();
    const char* prompt() const;

    Mode mode_;
    lock::Type type_;
    std::string purpose_;
    Callback onDone_;

    SecureString entry_;            // PIN digits or password (wipes itself)
    std::unique_ptr<InputMethod> keyboard_;   // password
    bool reveal_ = false;           // password shown as text
    int heldBar_ = -1;              // password bar button held (0 Show, 1 OK, 2 Paste)
    std::vector<int> dots_;         // pattern (zeroed when cleared)
    SecureString first_;            // Setup: first entry, awaiting confirmation
    std::string message_;
    float shake_ = 0;
    int checking_ = 0;              // frames until the (slow) check runs
    int heldKey_ = -1;
    bool done_ = false;
    bool tracing_ = false;
    float fingerX_ = 0, fingerY_ = 0;
};
