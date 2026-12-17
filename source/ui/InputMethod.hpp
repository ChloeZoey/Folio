#pragma once
// A way of entering text on the touch screen (keyboard, handwriting). The
// text editor talks only to this interface.

#include <memory>
#include <string>
#include <vector>

struct Input;
class Gfx;

struct TextEvent {
    enum Type { Insert, Backspace, Enter, Left, Right, Done, Cancel } type;
    std::string text;   // for Insert
};

class InputMethod {
public:
    virtual ~InputMethod() = default;
    // Reads touch/buttons for this frame and appends any resulting edits.
    virtual void update(const Input& in, float dt, std::vector<TextEvent>& out) = 0;
    // Draws on the bottom screen. The top 34 px are the editor's toolbar.
    virtual void draw(Gfx& g) = 0;
    virtual const char* name() const = 0;
    // The editor suggests a capital letter (start of text or sentence).
    virtual void setAutoCapitalize(bool on) { (void)on; }
    // The text before the cursor, after every change (for automatic spaces
    // and checking that a correction still applies).
    virtual void setTextBefore(const std::string& text) { (void)text; }
    // Turn anything still pending (unrecognized ink) into edits now, e.g.
    // before the editor closes.
    virtual void flush(std::vector<TextEvent>& out) { (void)out; }
    // B was pressed: undo something pending (a stroke) instead of deleting a
    // character? Returns true if it did.
    virtual bool undoPending() { return false; }
    // The editor is closing.
    virtual void finished(const std::string& text, bool saved) { (void)text; (void)saved; }
};

// Available methods; Settings::inputMethod stores the index.
enum class InputMethodId { Keyboard = 0, Handwriting = 1 };
constexpr int kInputMethodCount = 2;
std::unique_ptr<InputMethod> createInputMethod(InputMethodId id);
