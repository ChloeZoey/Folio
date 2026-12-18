#pragma once
// Full text editor: the text with a cursor fills the top screen, and the
// active input method (touch keyboard) fills the bottom screen.
//
//   app.push(std::make_unique<TextEditScene>("Alarm label", alarm.label,
//            TextEditScene::SingleLine, 32,
//            [](App& app, bool saved, const std::string& text) { ... }));
//
// Buttons: D-pad moves the cursor, B deletes, Y types a space, X Enter,
// START or A (single-line) finishes, SELECT cancels. The Circle Pad shows a
// highlight over the keys, suggestions and toolbar; A then taps it.

#include <functional>
#include <memory>
#include <string>

#include "core/Scene.hpp"
#include "core/SecureMem.hpp"
#include "ui/Focus.hpp"
#include "ui/InputMethod.hpp"
#include "ui/TextLayout.hpp"

class TextEditScene : public Scene {
public:
    enum Mode { SingleLine, MultiLine };
    using Callback = std::function<void(App& app, bool saved, const std::string& text)>;

    TextEditScene(std::string title, std::string initial, Mode mode, size_t maxChars, Callback onClose);
    ~TextEditScene() override;

    // Private fields (Passwords, 2FA Codes): nothing typed is learned into
    // word suggestions or handwriting. Private keeps the handwriting switch
    // (handwriting reads but learns nothing); Secret is keyboard only (the
    // password keyboard: no suggestions, no automatic capitals). The text is
    // wiped from memory when any editor closes (it is a SecureString; so are
    // the layout's and the input methods' copies), and with Private or
    // Secret the frame's glyph buffers are scrubbed too.
    enum Privacy { Normal, Private, Secret };
    TextEditScene& setPrivacy(Privacy p);
    // Called every frame with the input; returning false cancels the editor
    // (the callback gets saved = false). Passwords uses it to close the
    // editor when the vault locks itself (idle, sleep).
    TextEditScene& setGuard(std::function<bool(const Input&)> guard);

    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return title_.c_str(); }
    bool isOverlay() const override { return true; }
    bool handlesStart() const override { return true; }

private:
    void apply(App& app, const TextEvent& e);
    void insert(const std::string& s);
    void moveVertical(const Gfx& g, int dir);
    void finish(App& app, bool save);
    void updateAutoCaps();

    std::string title_;
    SecureString text_;
    Mode mode_;
    size_t maxChars_;
    Callback onClose_;
    std::unique_ptr<InputMethod> im_;
    Privacy privacy_ = Normal;
    std::function<bool(const Input&)> guard_;

    size_t cursor_ = 0;
    float goalX_ = -1;       // remembered x for up/down movement
    float scroll_ = 0;       // top line shown
    float blink_ = 0;
    bool closed_ = false;
    int held_ = -1;          // toolbar: 0 cancel, 1 done, 2 switch
    focus::Navigator nav_;   // button highlight, on the Circle Pad
    TextLayout layout_;
};
