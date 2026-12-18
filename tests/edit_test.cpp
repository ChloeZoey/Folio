// Host-side unit tests for the text editor's logic (words, paste, undo,
// shake detection). Run: tools/test.sh
#include "ui/EditMath.hpp"

#include <cmath>
#include <cstdio>
#include <functional>

using namespace editmath;
int fails = 0;
#define CHECK(cond)                                                    \
    do {                                                               \
        if (!(cond)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #cond); } \
    } while (0)

static std::string word(const std::string& t, size_t pos)
{
    size_t a, b;
    wordAt(t, pos, a, b);
    return t.substr(a, b - a);
}

// Feeds `seconds` of readings at 60 Hz; counts shakes.
static int shakes(ShakeDetector& d, float seconds, const std::function<void(float t, float& x, float& y, float& z)>& f)
{
    int n = 0;
    const float dt = 1.0f / 60;
    for (float t = 0; t < seconds; t += dt) {
        float x = 0, y = -1, z = 0;   // gravity
        f(t, x, y, z);
        if (d.feed(x, y, z, dt)) n++;
    }
    return n;
}

int main()
{
    // Words
    const std::string s = "Buy milk, then call Ann.";
    CHECK(word(s, 0) == "Buy");
    CHECK(word(s, 5) == "milk");
    CHECK(word(s, 8) == "milk");    // just after "milk" (before the comma)
    CHECK(word(s, 9) == "milk");    // after ", " goes back to the word before
    CHECK(word(s, 24) == "Ann");
    CHECK(word("  hello", 0) == "hello");   // nothing before: the next word
    CHECK(word("...", 1).empty());
    CHECK(word("don't stop", 2) == "don't");
    CHECK(word("caf\xC3\xA9 au lait", 2) == "caf\xC3\xA9");
    CHECK(prevWordStart(s, 8) == 4);
    CHECK(prevWordStart(s, 4) == 0);
    CHECK(prevWordStart(s, 10) == 4);
    CHECK(nextWordEnd(s, 0) == 3);
    CHECK(nextWordEnd(s, 3) == 8);
    CHECK(nextWordEnd(s, 24) == 24);

    // Paste
    CHECK(cleanPaste("a\r\nb\tc\x01", true, 100) == "a\nb c");
    CHECK(cleanPaste("a\nb", false, 100) == "a b");
    CHECK(cleanPaste("h\xC3\xA9llo", true, 2) == "h\xC3\xA9");
    CHECK(cleanPaste("\x80x\xC3", true, 9) == "x");   // broken UTF-8 dropped

    // Undo: a burst of typing is one step; a pause, a move or a different
    // kind of change starts the next.
    {
        UndoHistory u;
        std::string t;
        size_t c = 0;
        auto type = [&](const char* add, double now) {
            u.before(t, c, UndoHistory::Typing, now);
            t.insert(c, add);
            c += std::string(add).size();
        };
        type("H", 0); type("i", 0.2); type(" ", 0.4); type("you", 0.6);
        type(" there", 3.0);                       // after a pause
        CHECK(t == "Hi you there");
        u.before(t, c, UndoHistory::Deleting, 3.2); t.erase(--c); 
        u.before(t, c, UndoHistory::Deleting, 3.3); t.erase(--c);
        CHECK(t == "Hi you the");
        CHECK(u.undo(t, c) && t == "Hi you there" && c == t.size());
        CHECK(u.undo(t, c) && t == "Hi you");
        CHECK(u.canRedo());
        CHECK(u.redo(t, c) && t == "Hi you there");
        CHECK(u.undo(t, c) && u.undo(t, c) && t.empty() && c == 0);
        CHECK(!u.canUndo() && !u.undo(t, c));
        type("x", 10);
        CHECK(!u.canRedo());                       // a new change drops the redo steps
        u.breakStep();
        type("y", 10.1);
        CHECK(u.undo(t, c) && t == "x");
        // Paste is always its own step
        u.before(t, c, UndoHistory::Other, 11); t += "AB";
        u.before(t, c, UndoHistory::Other, 11.1); t += "CD";
        CHECK(u.undo(t, c) && t == "xAB");
        // Bounded
        UndoHistory big;
        for (int i = 0; i < 100; i++) big.before(std::to_string(i), 0, UndoHistory::Other, i);
        int steps = 0;
        std::string bt; size_t bc = 0;
        while (big.undo(bt, bc)) steps++;
        CHECK(steps == (int)UndoHistory::kMaxSteps);
    }

    // Shakes: back and forth at 3-6 Hz, 1.3-2 g, count once.
    for (float hz : {3.0f, 4.5f, 6.0f}) {
        for (float amp : {1.3f, 2.0f}) {
            ShakeDetector d;
            const int n = shakes(d, 2.0f, [&](float t, float& x, float&, float&) {
                if (t > 0.8f && t < 1.8f) x += amp * std::sin(2 * 3.14159265f * hz * (t - 0.8f));
            });
            if (n != 1) { fails++; printf("FAIL shake %.1f Hz %.1f g: %d shakes\n", hz, amp, n); }
        }
    }
    {   // A long shake still counts once (cooldown), a second one later counts again.
        ShakeDetector d;
        const int n = shakes(d, 6.0f, [&](float t, float&, float&, float& z) {
            if ((t > 0.8f && t < 2.3f) || (t > 4.6f && t < 5.4f)) z += 1.6f * std::sin(2 * 3.14159265f * 4 * t);
        });
        if (n != 2) { fails++; printf("FAIL two shakes: %d\n", n); }
    }
    // Not shakes: tilting, walking, setting it down, a single knock, small jitter.
    {
        ShakeDetector d;
        int n = shakes(d, 4.0f, [](float t, float& x, float& y, float&) {   // turning it 90 degrees in a second
            const float a = std::min(1.0f, std::max(0.0f, t - 1.0f)) * 1.5708f;
            x = std::sin(a); y = -std::cos(a);
        });
        CHECK(n == 0);
        d.reset();
        n = shakes(d, 6.0f, [](float t, float&, float& y, float& z) {       // walking: 2 Hz, 0.35 g bounce
            y += 0.35f * std::sin(2 * 3.14159265f * 2 * t);
            z += 0.15f * std::sin(2 * 3.14159265f * 1 * t);
        });
        CHECK(n == 0);
        d.reset();
        n = shakes(d, 3.0f, [](float t, float&, float& y, float&) {         // set down on a table: a thud and a rebound
            if (t > 1.0f && t < 1.05f) y += 2.5f;
            if (t > 1.05f && t < 1.1f) y -= 1.2f;
            if (t > 1.1f && t < 1.15f) y += 0.5f;
        });
        CHECK(n == 0);
        d.reset();
        n = shakes(d, 3.0f, [](float t, float& x, float&, float& z) {       // stylus taps: small sharp jitter
            const int frame = (int)(t * 60);
            if (frame % 20 == 0) { z += 0.6f; x -= 0.3f; }
        });
        CHECK(n == 0);
        d.reset();
        n = shakes(d, 3.0f, [](float t, float& x, float&, float&) {         // a slow wave of the arm, 1 Hz
            x += 1.2f * std::sin(2 * 3.14159265f * 1.0f * t);
        });
        CHECK(n == 0);
        d.reset();
        n = shakes(d, 0.4f, [](float t, float& x, float&, float&) {         // right after opening: warming up
            x += 2.0f * std::sin(2 * 3.14159265f * 5 * t);
        });
        CHECK(n == 0);
    }

    if (fails) { printf("edit_test: %d failure(s)\n", fails); return 1; }
    printf("edit_test: all passed\n");
    return 0;
}
