#pragma once
// A way of entering text on the touch screen. The text editor talks only to
// this interface, so new methods (e.g. Graffiti-style single-stroke letters)
// can be added without touching the editor or any app.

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
};

// Available methods. Add new ones here (and to Settings) when implemented.
enum class InputMethodId { Keyboard /*, Graffiti */ };
std::unique_ptr<InputMethod> createInputMethod(InputMethodId id);
