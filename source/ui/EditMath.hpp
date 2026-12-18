#pragma once
// The text editor's logic that needs no screen: word boundaries for
// selecting and moving by word, the undo history, and shake detection for
// "shake to undo". Free of 3DS APIs so it is unit-tested on the PC
// (tests/edit_test.cpp). Offsets are UTF-8 byte offsets.

#include <cstddef>
#include <string>
#include <vector>

#include "core/SecureMem.hpp"

namespace editmath {

// Letters, digits, apostrophes and any non-ASCII character make up words.
bool isWordByte(unsigned char c);

// The word at or just before `pos` as [start, end). When `pos` is between
// words (spaces, punctuation), the word before it; if there is none, the
// one after. An empty range when the text has no words at all.
void wordAt(const std::string& text, size_t pos, size_t& start, size_t& end);
// Ctrl+Left / Ctrl+Right: the start of this or the previous word, the end
// of this or the next word.
size_t prevWordStart(const std::string& text, size_t pos);
size_t nextWordEnd(const std::string& text, size_t pos);

// Pasted text made fit for a field: control characters dropped (tabs become
// spaces), newlines become spaces in single-line fields, and cut to
// `room` characters without splitting a character.
std::string cleanPaste(const std::string& text, bool multiLine, size_t room);

// Undo history. Call before() just ahead of every change; a burst of the
// same kind of change (typing, deleting) is one step, so "Undo" takes back
// what was typed since the last pause, cursor move or other kind of change.
class UndoHistory {
public:
    enum Kind { Typing, Deleting, Other };   // Other (paste, cut) is always its own step
    static constexpr double kPause = 1.5;    // seconds without changes that end a step
    static constexpr size_t kMaxSteps = 40;

    void before(const std::string& text, size_t cursor, Kind kind, double now);
    void breakStep() { open_ = false; }      // the cursor moved: the next change starts a step
    bool canUndo() const { return !undo_.empty(); }
    bool canRedo() const { return !redo_.empty(); }
    // Restore the text as it was before the last step (or after it, redo).
    bool undo(std::string& text, size_t& cursor);
    bool redo(std::string& text, size_t& cursor);
    void clear();

private:
    struct Snap {
        SecureString text;   // may be a password: wipes itself
        size_t cursor;
    };
    std::vector<Snap> undo_, redo_;
    Kind kind_ = Other;
    double last_ = -1e9;
    bool open_ = false;
};

// Recognizes a deliberate shake of the console, from accelerometer readings
// in g (any fixed axes). A shake is several sharp jolts back and forth in
// quick succession; tilting, walking, putting the console down or tapping
// the screen are not.
class ShakeDetector {
public:
    static constexpr float kJolt = 0.9f;       // g away from gravity that counts as a jolt
    static constexpr float kCalm = 0.45f;      // below this, the next jolt may be any direction
    static constexpr float kMaxGap = 0.45f;    // s between alternating jolts
    static constexpr int kJolts = 4;           // alternating jolts needed (two back-and-forths)
    static constexpr float kCooldown = 2.0f;   // s after a shake before another counts
    static constexpr float kWarmup = 0.5f;     // s after reset before anything counts

    // One reading; dt is the time since the last one. True once per shake.
    bool feed(float x, float y, float z, float dt);
    void reset();

private:
    bool init_ = false;
    float gx_ = 0, gy_ = 0, gz_ = 0;    // gravity (slow average)
    float dx_ = 0, dy_ = 0, dz_ = 0;    // direction of the last jolt
    float t_ = 0, lastJolt_ = -10, cooldown_ = 0;
    int count_ = 0;
    bool armed_ = true;
};

} // namespace editmath
