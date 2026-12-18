#pragma once
// A way of entering text on the touch screen (keyboard, handwriting). The
// text editor talks only to this interface.

#include <memory>
#include <string>
#include <vector>

struct Input;
class Gfx;

// The editor's toolbar across the top of the bottom screen: small icon
// buttons (Cancel, switch input method | Edit, Done) at the ends, and between
// them a strip where the input method shows its suggestions. The input
// method has the rest of the screen, from kImTop down.
namespace imbar {
constexpr float kY = 4, kH = 28, kBtnW = 40;
constexpr float kCancelX = 4, kSwitchX = 48, kDoneX = 320 - 4 - kBtnW, kEditX = kDoneX - 4 - kBtnW;
constexpr float kStripX = 96, kStripW = kEditX - 6 - kStripX;
constexpr float kImTop = 36;
} // namespace imbar

struct TextEvent {
    enum Type { Insert, Backspace, Enter, Left, Right, Done, Cancel } type;
    std::string text;   // for Insert
};

class InputMethod {
public:
    virtual ~InputMethod() = default;
    // Reads touch/buttons for this frame and appends any resulting edits.
    virtual void update(const Input& in, float dt, std::vector<TextEvent>& out) = 0;
    // Draws on the bottom screen: suggestions in the toolbar strip, the rest
    // from imbar::kImTop down.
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
// The keyboard for secrets (lock passwords): no suggestions, no automatic
// capitals, and nothing typed is learned into the word list.
std::unique_ptr<InputMethod> createPasswordKeyboard();
// The same for private fields (Passwords, 2FA Codes): the keyboard for
// secrets, or handwriting that reads with the dictionary but learns nothing
// (no words, no letter shapes).
std::unique_ptr<InputMethod> createPrivateInputMethod(InputMethodId id);
