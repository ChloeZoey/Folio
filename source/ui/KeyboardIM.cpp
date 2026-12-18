// Touch QWERTY keyboard input method.
//  - Keys commit when the stylus lifts, so you can slide to correct a miss.
//  - A balloon shows the key under the stylus.
//  - Shift: tap for one capital, double-tap for caps lock.  "?123" for symbols.
//  - Holding Del repeats.  L = shift (on release; L + D-Pad selects), R = symbols.
//  - Word suggestions (Settings): the editor's toolbar strip completes the
//    word being typed, or offers a fix for a typo; tapping one replaces the
//    word and adds a space. Learns the words you save (shared with handwriting).
//  - Keys and suggestions record their rects for the editor's button
//    highlight (focus::Navigator), which taps them like the stylus.

#include <3ds.h>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "core/Input.hpp"
#include "core/SecureMem.hpp"
#include "core/Settings.hpp"
#include "core/Sound.hpp"
#include "hw/Handwriting.hpp"
#include "hw/HandwritingStore.hpp"
#include "ui/Focus.hpp"
#include "ui/Gfx.hpp"
#include "ui/InputMethod.hpp"
#include "ui/Theme.hpp"
#include "ui/Widgets.hpp"

using namespace theme;

namespace {

enum Special { None, Shift, Del, Sym, Enter, Space };

struct KeySpec {
    const char* label;   // for letters: lowercase; uppercase is derived
    float units;         // width in key units (a row is 10 units)
    Special special = None;
};

constexpr int kRows = 5;
constexpr float kTop = imbar::kImTop, kGap = 3;
constexpr float kSuggX = imbar::kStripX, kSuggY = imbar::kY, kSuggW = imbar::kStripW, kSuggH = imbar::kH;
constexpr int kSuggestions = 3;
constexpr float kUnit = (320 - 6) / 10.0f;

using Row = std::vector<KeySpec>;

const Row& rowFor(int layer, int r)
{
    static const Row letters[kRows] = {
        {{"1", 1}, {"2", 1}, {"3", 1}, {"4", 1}, {"5", 1}, {"6", 1}, {"7", 1}, {"8", 1}, {"9", 1}, {"0", 1}},
        {{"q", 1}, {"w", 1}, {"e", 1}, {"r", 1}, {"t", 1}, {"y", 1}, {"u", 1}, {"i", 1}, {"o", 1}, {"p", 1}},
        {{"a", 1}, {"s", 1}, {"d", 1}, {"f", 1}, {"g", 1}, {"h", 1}, {"j", 1}, {"k", 1}, {"l", 1}, {"'", 1}},
        {{"", 1.5f, Shift}, {"z", 1}, {"x", 1}, {"c", 1}, {"v", 1}, {"b", 1}, {"n", 1}, {"m", 1}, {"", 1.5f, Del}},
        {{"?123", 1.5f, Sym}, {",", 1}, {"space", 5, Space}, {".", 1}, {"", 1.5f, Enter}},
    };
    static const Row symbols[kRows] = {
        {{"1", 1}, {"2", 1}, {"3", 1}, {"4", 1}, {"5", 1}, {"6", 1}, {"7", 1}, {"8", 1}, {"9", 1}, {"0", 1}},
        {{"@", 1}, {"#", 1}, {"$", 1}, {"%", 1}, {"&", 1}, {"*", 1}, {"(", 1}, {")", 1}, {"-", 1}, {"+", 1}},
        {{"!", 1}, {"?", 1}, {"\"", 1}, {"'", 1}, {":", 1}, {";", 1}, {"/", 1}, {"=", 1}, {"_", 1}, {"~", 1}},
        {{"", 1.5f, Shift}, {"[", 1}, {"]", 1}, {"{", 1}, {"}", 1}, {"<", 1}, {">", 1}, {"\\", 1}, {"", 1.5f, Del}},
        {{"ABC", 1.5f, Sym}, {",", 1}, {"space", 5, Space}, {".", 1}, {"", 1.5f, Enter}},
    };
    return layer == 0 ? letters[r] : symbols[r];
}

struct Hit { int row = -1, col = -1; };

class KeyboardIM : public InputMethod {
public:
    explicit KeyboardIM(bool secret = false) : secret_(secret)
    {
        if (settings().wordSuggestions && !secret) lex_ = &hwstore::recognizer().lexicon();
        rowH_ = (240 - top_ - 2) / kRows;
    }
    void update(const Input& in, float dt, std::vector<TextEvent>& out) override;
    void draw(Gfx& g) override;
    const char* name() const override { return "Keyboard"; }
    void setAutoCapitalize(bool on) override { if (!capsLock_ && !secret_) autoShift_ = on; }
    void setTextBefore(const std::string& text) override;
    void finished(const std::string& text, bool saved) override;

private:
    Hit hitAt(int x, int y) const;
    void keyRect(int row, int col, float& x, float& y, float& w, float& h) const;
    void activate(const KeySpec& k, std::vector<TextEvent>& out);
    bool upper() const { return shift_ || capsLock_ || autoShift_; }
    int suggestionAt(float x) const;
    void layoutSuggestions(Gfx& g);
    void pickSuggestion(int i, std::vector<TextEvent>& out);

    const bool secret_;
    int layer_ = 0;
    bool shift_ = false, capsLock_ = false, autoShift_ = false;
    float lastShiftTap_ = -10;
    float time_ = 0;
    Hit pressed_;
    float delHeld_ = 0, delRepeat_ = 0;

    float top_ = kTop, rowH_ = 40;
    hw::Lexicon* lex_ = nullptr;          // null when suggestions are off
    SecureString before_;                 // text before the cursor (may be a password: wipes itself)
    SecureString partial_;                // the word being typed (end of before_)
    std::vector<std::string> sugg_;
    std::vector<float> suggX_, suggW_;    // chip layout, from the last draw
    int suggHeld_ = -1;
    bool delTouched_ = false;             // the stylus went down on Del (it deletes then)
    bool autoSpaced_ = false;             // a suggestion just added a space
    bool lChord_ = true;                  // L was used with the D-Pad (not shift)
};

std::string matchCase(std::string word, const std::string& typed)
{
    bool allUpper = typed.size() >= 2;
    for (char c : typed) if (!isupper((unsigned char)c) && c != '\'') allUpper = false;
    if (allUpper) { for (char& c : word) c = (char)toupper((unsigned char)c); }
    else if (!typed.empty() && isupper((unsigned char)typed[0])) word[0] = (char)toupper((unsigned char)word[0]);
    return word;
}

void KeyboardIM::setTextBefore(const std::string& text)
{
    before_ = text;
    sugg_.clear();
    size_t i = text.size();
    while (i > 0 && (isalpha((unsigned char)text[i - 1]) || text[i - 1] == '\'')) i--;
    partial_.wipe();
    partial_.append(text, i, std::string::npos);
    if (!lex_ || partial_.empty() || (i > 0 && isdigit((unsigned char)text[i - 1]))) return;

    std::string lower = partial_;
    for (char& c : lower) c = (char)tolower((unsigned char)c);
    std::vector<std::string> words;
    // A typo first (when what's typed isn't a word), then completions.
    if (lower.size() >= 2 && !lex_->contains(lower))
        for (const std::string& w : lex_->corrections(lower, 2)) words.push_back(w);
    for (const std::string& w : lex_->complete(lower, kSuggestions)) words.push_back(w);
    for (const std::string& w : words) {
        const std::string shown = matchCase(w, partial_);
        if (shown != partial_ && std::find(sugg_.begin(), sugg_.end(), shown) == sugg_.end()) sugg_.push_back(shown);
        if ((int)sugg_.size() == kSuggestions) break;
    }
}

void KeyboardIM::finished(const std::string& text, bool saved)
{
    if (!lex_ || !saved) return;
    lex_->learnText(text);   // your words (names, jargon) are suggested next time
    hwstore::markDirty();
    hwstore::save();
}

// As many suggestions as fit in the strip, each as wide as its word.
void KeyboardIM::layoutSuggestions(Gfx& g)
{
    suggX_.clear();
    suggW_.clear();
    float x = kSuggX;
    for (const std::string& s : sugg_) {
        const float w = std::min(kSuggW, std::max(40.0f, g.textWidth(s.c_str(), 0.45f) + 18));
        if (x + w > kSuggX + kSuggW) break;
        suggX_.push_back(x);
        suggW_.push_back(w);
        x += w + 4;
    }
}

int KeyboardIM::suggestionAt(float x) const
{
    for (size_t i = 0; i < suggX_.size() && i < sugg_.size(); i++)
        if (x >= suggX_[i] && x < suggX_[i] + suggW_[i]) return (int)i;
    return -1;
}

void KeyboardIM::pickSuggestion(int i, std::vector<TextEvent>& out)
{
    for (size_t k = 0; k < partial_.size(); k++) out.push_back({TextEvent::Backspace, ""});
    out.push_back({TextEvent::Insert, sugg_[i] + " "});
    autoSpaced_ = true;
    shift_ = false;
    autoShift_ = false;
    sound::play(Sfx::Tap);
}

void KeyboardIM::keyRect(int row, int col, float& x, float& y, float& w, float& h) const
{
    const Row& r = rowFor(layer_, row);
    float units = 0;
    for (int i = 0; i < col; i++) units += r[i].units;
    x = 3 + units * kUnit;
    y = top_ + row * rowH_;
    w = r[col].units * kUnit - kGap;
    h = rowH_ - kGap;
}

Hit KeyboardIM::hitAt(int px, int py) const
{
    Hit h;
    if (py < top_) return h;
    int row = (int)((py - top_) / rowH_);
    if (row < 0 || row >= kRows) return h;
    const Row& r = rowFor(layer_, row);
    for (int c = 0; c < (int)r.size(); c++) {
        float x, y, w, kh;
        keyRect(row, c, x, y, w, kh);
        if (px >= x - kGap * 0.5f && px < x + w + kGap * 0.5f) {
            h.row = row;
            h.col = c;
            return h;
        }
    }
    return h;
}

void KeyboardIM::activate(const KeySpec& k, std::vector<TextEvent>& out)
{
    const bool autoSpaced = autoSpaced_;
    autoSpaced_ = false;
    if (k.special == Shift || k.special == Sym) autoSpaced_ = autoSpaced;   // still pending
    switch (k.special) {
    case Shift:
        if (layer_ == 1) break;
        if (time_ - lastShiftTap_ < 0.35f) {   // double tap
            capsLock_ = true;
            shift_ = false;
        } else if (capsLock_) {
            capsLock_ = false;
        } else {
            shift_ = !(shift_ || autoShift_);
            autoShift_ = false;
        }
        lastShiftTap_ = time_;
        sound::play(Sfx::Toggle);
        return;
    case Sym:
        layer_ = 1 - layer_;
        sound::play(Sfx::Toggle);
        return;
    case Del:
        out.push_back({TextEvent::Backspace, ""});
        break;
    case Enter:
        out.push_back({TextEvent::Enter, ""});
        break;
    case Space:
        out.push_back({TextEvent::Insert, " "});
        break;
    case None: {
        std::string t = k.label;
        if (layer_ == 0 && upper() && t.size() == 1 && t[0] >= 'a' && t[0] <= 'z') t[0] = (char)(t[0] - 32);
        // "word " + "." -> "word. " after picking a suggestion
        if (autoSpaced && t.size() == 1 && strchr(".,!?;:", t[0]) && !before_.empty() && before_.back() == ' ') {
            out.push_back({TextEvent::Backspace, ""});
            t += " ";
        }
        out.push_back({TextEvent::Insert, t});
        shift_ = false;
        autoShift_ = false;
        break;
    }
    }
    sound::play(Sfx::Tap);
}

void KeyboardIM::update(const Input& in, float dt, std::vector<TextEvent>& out)
{
    time_ += dt;
    suggHeld_ = -1;
    if (lex_) {
        if (in.holdingIn(kSuggX, kSuggY, kSuggW, kSuggH)) suggHeld_ = suggestionAt(in.x);
        if (in.tappedIn(kSuggX, kSuggY, kSuggW, kSuggH)) {
            const int i = suggestionAt(in.x);
            if (i >= 0) pickSuggestion(i, out);
        }
    }
    // L is shift when pressed on its own: on release, so that L + D-Pad
    // (selecting text in the editor) doesn't also shift.
    if (in.pressed(KEY_L)) lChord_ = false;
    if ((in.held & KEY_L) && in.pressed(KEY_DLEFT | KEY_DRIGHT | KEY_DUP | KEY_DDOWN)) lChord_ = true;
    if ((in.up & KEY_L) && !lChord_) activate({"", 1, Shift}, out);
    if (in.pressed(KEY_R)) activate({"", 1, Sym}, out);

    if (in.touching) {
        Hit h = hitAt(in.x, in.y);
        if (in.touchDown) delTouched_ = false;
        if (in.touchDown && h.row >= 0 && rowFor(layer_, h.row)[h.col].special == Del) {
            delTouched_ = true;
            out.push_back({TextEvent::Backspace, ""});   // immediate, then repeat
            sound::play(Sfx::Tap);
            delHeld_ = 0;
            delRepeat_ = 0;
        }
        pressed_ = h;
        // Held Del repeats after a short delay.
        if (h.row >= 0 && rowFor(layer_, h.row)[h.col].special == Del && in.startedIn(0, top_, 320, 240)) {
            delHeld_ += dt;
            if (delHeld_ > 0.45f) {
                delRepeat_ += dt;
                while (delRepeat_ > 0.06f) {
                    delRepeat_ -= 0.06f;
                    out.push_back({TextEvent::Backspace, ""});
                }
            }
        }
    }
    if (in.touchUp) {
        Hit h = hitAt(in.x, in.y);
        if (h.row >= 0 && in.startedIn(0, top_, 320, 240)) {
            const KeySpec& k = rowFor(layer_, h.row)[h.col];
            // Del already deleted when touched; a tap from the button
            // highlight never touched it.
            if (k.special != Del || !delTouched_) activate(k, out);
        }
        pressed_ = Hit{};
        delTouched_ = false;
    }
}

void drawShiftIcon(Gfx& g, float cx, float cy, u32 color, bool filled)
{
    g.tri(cx, cy - 8, cx - 8, cy, cx + 8, cy, color);
    g.rect(cx - 4, cy, 8, 6, color);
    if (!filled) {
        g.tri(cx, cy - 5, cx - 4.5f, cy - 0.8f, cx + 4.5f, cy - 0.8f, ui(hex(0xE4EAF0)));
        g.rect(cx - 2, cy - 1, 4, 5, ui(hex(0xE4EAF0)));
    }
}

void drawDelIcon(Gfx& g, float cx, float cy, u32 color)
{
    g.tri(cx - 11, cy, cx - 4, cy - 7, cx - 4, cy + 7, color);
    g.rect(cx - 4, cy - 7, 14, 14, color);
    g.line(cx - 1, cy - 3.5f, cx + 6, cy + 3.5f, 1.8f, ui(hex(0xE4EAF0)));
    g.line(cx - 1, cy + 3.5f, cx + 6, cy - 3.5f, 1.8f, ui(hex(0xE4EAF0)));
}

void drawEnterIcon(Gfx& g, float cx, float cy, u32 color)
{
    g.rect(cx + 4, cy - 8, 2.5f, 10, color);
    g.rect(cx - 6, cy, 12.5f, 2.5f, color);
    g.tri(cx - 10, cy + 1.25f, cx - 5, cy - 4, cx - 5, cy + 6.5f, color);
}

void KeyboardIM::draw(Gfx& g)
{
    if (lex_) {
        layoutSuggestions(g);
        for (size_t i = 0; i < suggX_.size(); i++)
            drawChip(g, suggX_[i], kSuggY, suggW_[i], kSuggH, sugg_[i].c_str(), false, suggHeld_ == (int)i, kAccentDeep);
    }
    for (int r = 0; r < kRows; r++) {
        const Row& row = rowFor(layer_, r);
        for (int c = 0; c < (int)row.size(); c++) {
            const KeySpec& k = row[c];
            float x, y, w, h;
            keyRect(r, c, x, y, w, h);
            focus::add(x, y, w, h);
            const bool held = pressed_.row == r && pressed_.col == c;
            const bool special = k.special != None && k.special != Space;
            u32 top = special ? ui(hex(0xDCE3EA)) : ui(hex(0xFFFFFF, 0xF6));
            u32 bot = special ? ui(hex(0xC7D1DB)) : ui(hex(0xE9EFF4, 0xF6));
            if (k.special == Enter) { top = lerp(kAccent, kWhite, 0.2f); bot = kAccentDeep; }
            if (k.special == Shift && (shift_ || capsLock_ || autoShift_) && layer_ == 0) {
                top = lerp(ui(hex(0xFFFFFF)), kAccent, 0.25f); bot = lerp(ui(hex(0xF4F8FB)), kAccent, 0.25f);
            }
            if (held) { top = lerp(top, kInk, 0.15f); bot = lerp(bot, kInk, 0.15f); }
            g.roundRect(x, y + 1.5f, w, h, 7, kShadow);
            g.roundRectV(x, y, w, h, 7, top, bot);

            const float cx = x + w * 0.5f, cy = y + h * 0.5f;
            switch (k.special) {
            case Shift:
                if (layer_ == 0) {
                    drawShiftIcon(g, cx, cy, capsLock_ ? kAccentDeep : kInk, shift_ || capsLock_ || autoShift_);
                    if (capsLock_) g.rect(cx - 6, cy + 8, 12, 2, kAccentDeep);
                }
                break;
            case Del: drawDelIcon(g, cx, cy, kInk); break;
            case Enter: drawEnterIcon(g, cx, cy, kWhite); break;
            default: {
                std::string t = k.label;
                if (layer_ == 0 && upper() && t.size() == 1 && t[0] >= 'a' && t[0] <= 'z') t[0] = (char)(t[0] - 32);
                const float scale = t.size() > 1 ? 0.45f : 0.62f;
                g.text(t.c_str(), cx, cy - g.lineHeight(scale) * 0.5f, scale,
                       k.special == Space ? kInkSoft : kInk, Align::Center);
            }
            }
        }
    }

    // Balloon over the pressed character key.
    if (pressed_.row >= 0) {
        const KeySpec& k = rowFor(layer_, pressed_.row)[pressed_.col];
        if (k.special == None) {
            float x, y, w, h;
            keyRect(pressed_.row, pressed_.col, x, y, w, h);
            std::string t = k.label;
            if (layer_ == 0 && upper() && t.size() == 1 && t[0] >= 'a' && t[0] <= 'z') t[0] = (char)(t[0] - 32);
            const float bw = w + 16, bh = 46, bx = x + w * 0.5f - bw * 0.5f, by = std::max(2.0f, y - bh - 2);
            g.roundRect(bx, by + 2, bw, bh, 10, kShadow);
            g.roundRect(bx, by, bw, bh, 10, ui(kWhite));
            g.text(t.c_str(), bx + bw * 0.5f, by + (bh - g.lineHeight(0.95f)) * 0.5f, 0.95f, kInk, Align::Center);
        }
    }
}

} // namespace

std::unique_ptr<InputMethod> createKeyboardIM()
{
    return std::make_unique<KeyboardIM>();
}

std::unique_ptr<InputMethod> createPasswordKeyboard()
{
    return std::make_unique<KeyboardIM>(true);
}
