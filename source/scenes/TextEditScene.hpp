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
//
// Editing: the Edit button (beside Done) has Select, Select word, Select
// all, Paste, Undo and Redo. Selecting swaps the keyboard for a panel: drag
// on it (or use the D-Pad; L + D-Pad by word) to move the selection's end,
// then Cut, Copy, Paste or Delete; B goes back to typing. L + D-Pad while
// typing starts selecting too. Shaking the console offers to undo typing
// (Settings > Shake to undo); the accelerometer is on only while an editor is.

#include <algorithm>
#include <functional>
#include <memory>
#include <string>

#include "core/Scene.hpp"
#include "core/SecureMem.hpp"
#include "ui/EditMath.hpp"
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
    // Opens with the select panel up, from anchor to cursor (byte offsets).
    void startSelecting(size_t anchor, size_t cursor);

    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return title_.c_str(); }
    bool isOverlay() const override { return true; }
    bool handlesStart() const override { return true; }

private:
    void apply(App& app, const TextEvent& e);
    void insert(const std::string& s, editmath::UndoHistory::Kind kind = editmath::UndoHistory::Typing);
    // Editing
    void openEditMenu(App& app);
    void updateSelecting(App& app, const Input& in);
    size_t selStart() const { return std::min(anchor_, cursor_); }
    size_t selEnd() const { return std::max(anchor_, cursor_); }
    void copySelection(App& app, bool cut);
    void deleteSelection();
    void paste(App& app);
    void undo(App& app, bool redo);
    void checkShake(App& app, float dt);
    void drawSelectPanel(Gfx& g);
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
    int held_ = -1;          // toolbar: 0 cancel, 1 done, 2 switch, 3 edit
    // Selecting: the selection runs from anchor_ to cursor_ (either order).
    bool selecting_ = false;
    size_t anchor_ = 0;
    int selHeld_ = -1;       // select panel button held
    float dragX_ = 0, dragY_ = 0;   // stylus travel on the panel not yet turned into moves
    int lastX_ = 0, lastY_ = 0;
    editmath::UndoHistory undo_;
    double clock_ = 0;       // seconds since opening (undo steps)
    editmath::ShakeDetector shake_;
    bool accel_ = false;     // we turned the accelerometer on
    bool pastedSecret_ = false;   // a copied password went in: learn nothing from this text
    focus::Navigator nav_;   // button highlight, on the Circle Pad
    TextLayout layout_;
};
