// Handwriting input method: write words the way you normally print them.
//  - Write on the pad between the guide lines; letters may be any size,
//    in any stroke order, with dots and crosses added whenever.
//  - Pausing for a moment turns the ink into text (with a space before it
//    when needed). Space / Enter do it right away.
//  - The editor's toolbar strip offers other readings of the last word;
//    tapping one fixes the word and teaches the recognizer (saved privately).
//  - Del removes the last stroke while there is ink, otherwise a character.
//  - When the ink reaches the right edge it slides left to make room.

#include <3ds.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "core/DebugOpen.hpp"
#include "core/SecureMem.hpp"
#include "core/Input.hpp"
#include "core/Sound.hpp"
#include "core/Utf8.hpp"
#include "hw/Handwriting.hpp"
#include "hw/HandwritingStore.hpp"
#include "hw/Pad.hpp"
#include "ui/Gfx.hpp"
#include "ui/InputMethod.hpp"
#include "ui/Theme.hpp"
#include "ui/Widgets.hpp"

using namespace theme;

namespace {

// Layout (bottom screen). Candidates go in the editor's toolbar strip, so
// the pad reaches up to just below the toolbar: taller than the shared
// hwpad rect (same x, guide lines and bottom, so ink means the same).
constexpr float kCandX = imbar::kStripX, kCandY = imbar::kY, kCandW = imbar::kStripW, kCandH = imbar::kH;
using hwpad::kPadX;
using hwpad::kPadW;
using hwpad::kBaseline;
using hwpad::kXHeight;
constexpr float kPadY = imbar::kImTop + 2;
constexpr float kPadH = hwpad::kPadY + hwpad::kPadH - kPadY;
constexpr float kBtnY = 210, kBtnH = 27;
constexpr float kSpaceX = 4, kSpaceW = 150;
constexpr float kDelX = 158, kDelW = 76;
constexpr float kEnterX = 238, kEnterW = 78;

constexpr float kCommitDelay = 1.3f;    // pause (s) that ends a word (long enough for slow letters)
constexpr float kPanEdge = 250;         // ink past this x slides left...
constexpr float kPanTo = 150;           // ...to end here

bool endsWith(const std::string& s, const std::string& tail)
{
    return s.size() >= tail.size() && s.compare(s.size() - tail.size(), tail.size(), tail) == 0;
}

class HandwritingIM : public InputMethod {
public:
    explicit HandwritingIM(bool learn = true) : rec_(hwstore::recognizer()), learn_(learn)
    {
        if (debugFlag("/ink")) debugWrite("Buy milk");
    }
    ~HandwritingIM() override { hwstore::save(); }

    void update(const Input& in, float dt, std::vector<TextEvent>& out) override;
    void draw(Gfx& g) override;
    const char* name() const override { return "Handwriting"; }
    void setAutoCapitalize(bool on) override { autoCap_ = on; }
    void setTextBefore(const std::string& text) override { before_ = text; }
    void flush(std::vector<TextEvent>& out) override { commit(out); }
    bool undoPending() override;
    void finished(const std::string& text, bool saved) override;

private:
    struct Last {
        SecureString text;                      // as inserted (without the auto space)
        std::vector<std::string> alternatives;
        std::vector<std::string> chars;         // per group
        std::vector<hw::Group> groups;
        std::vector<hw::Stroke> strokes;        // line units, normalized to the writing size
    };

    void commit(std::vector<TextEvent>& out);
    void debugWrite(const char* text);
    void choose(size_t alt, std::vector<TextEvent>& out);
    bool lastStillValid() const { return hasLast_ && endsWith(before_, last_.text); }
    int candidateAt(float x) const;
    void layoutCandidates(Gfx* g);

    hw::Recognizer& rec_;
    const bool learn_;   // false for private fields (Passwords, 2FA Codes): reads, never learns
    std::vector<std::vector<hw::P>> ink_;   // pad pixels, x includes pan_
    bool drawing_ = false;
    float idle_ = 0;          // seconds since the pen last lifted
    bool readNext_ = false;   // recognize on the next frame (after drawing "Reading")
    float pan_ = 0, panTarget_ = 0;

    bool autoCap_ = false;
    SecureString before_;   // text before the cursor: wipes itself (private fields)
    bool hasLast_ = false;
    Last last_;

    std::vector<float> candX_, candW_;   // chip layout, from the last draw
    int candHeld_ = -1;
    int btnHeld_ = -1;                   // 0 space, 1 del, 2 enter
    float delHeld_ = 0, delRepeat_ = 0;
};

bool HandwritingIM::undoPending()
{
    if (ink_.empty()) return false;
    ink_.pop_back();
    drawing_ = false;
    idle_ = 0;
    if (ink_.empty()) pan_ = panTarget_ = 0;
    sound::play(Sfx::Tap);
    return true;
}

void HandwritingIM::finished(const std::string& text, bool saved)
{
    if (!saved || !learn_) return;
    // Words the user keeps are worth knowing next time (names, jargon).
    rec_.lexicon().learnText(text);
    hwstore::markDirty();
    hwstore::save();
}

void HandwritingIM::commit(std::vector<TextEvent>& out)
{
    readNext_ = false;
    drawing_ = false;
    if (ink_.empty()) return;

    std::vector<hw::Stroke> strokes;
    for (const auto& s : ink_) {
        hw::Stroke st;
        for (const hw::P& p : s) st.push_back(hwpad::toLine(p.x, p.y));
        strokes.push_back(std::move(st));
    }
    ink_.clear();
    pan_ = panTarget_ = 0;

    const u64 t0 = svcGetSystemTick();
    const hw::Result r = rec_.recognize(strokes, autoCap_);
    if (learn_ && debugFlag("/ink")) {   // timing for screenshots/debugging only (never private text)
        if (FILE* f = fopen("sdmc:/3ds/Folio/hw-timing.txt", "w")) {
            fprintf(f, "%.1f ms for %zu strokes -> %s\n", (svcGetSystemTick() - t0) / (double)SYSCLOCK_ARM11 * 1000.0,
                    strokes.size(), r.text.c_str());
            fclose(f);
        }
    }
    if (r.text.empty()) return;

    // A space before the new text when it continues after a word, unless the
    // new text is punctuation that attaches to it (". , ' ...").
    const char prev = before_.empty() ? '\n' : before_.back();
    const char first = r.text[0];
    const bool prevWordy = isalnum((unsigned char)prev) || strchr(".,!?;:)\"'", prev);
    const bool firstWordy = isalnum((unsigned char)first) || strchr("(&@", first);
    const std::string prefix = prevWordy && firstWordy ? " " : "";
    out.push_back({TextEvent::Insert, prefix + r.text});

    hasLast_ = true;
    last_.text = r.text;
    last_.alternatives = r.alternatives;
    last_.chars = r.chars;
    last_.groups = r.groups;
    last_.strokes = r.ink;   // normalized to the writing size found, as the groups index it
    sound::play(Sfx::Tap);
}

// Screenshots: "write" text with the built-in letter shapes, slanted and
// wobbly like a hand would (there is no way to inject touch in an emulator).
void HandwritingIM::debugWrite(const char* text)
{
    float x = 0.3f;
    unsigned seed = 7;
    auto rnd = [&]() { seed = seed * 1103515245u + 12345u; return ((seed >> 16) & 0x7FFF) / 32767.0f - 0.5f; };
    for (const char* c = text; *c; c++) {
        if (*c == ' ') { x += 0.9f; continue; }
        for (const auto& shape : rec_.builtinShapes()) {
            if (shape.ch != std::string(1, *c)) continue;
            float x0 = 1e9f, x1 = -1e9f;
            for (const auto& st : shape.strokes) for (const hw::P& p : st) { x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); }
            const float size = 1.1f + rnd() * 0.12f, phase = rnd() * 6;
            for (const auto& st : shape.strokes) {
                std::vector<hw::P> s;
                int k = 0;
                for (const hw::P& p : st) {
                    const float lx = x + (p.x - x0) * size - 0.12f * p.y + 0.025f * std::sin(phase + k * 0.5f);
                    const float ly = p.y * size + 0.025f * std::cos(phase + k++ * 0.4f);
                    s.push_back({kPadX + 10 + lx * kXHeight, kBaseline + ly * kXHeight});
                }
                ink_.push_back(std::move(s));
            }
            x += (x1 - x0) * size + 0.25f;
            break;
        }
    }
}

void HandwritingIM::choose(size_t alt, std::vector<TextEvent>& out)
{
    if (!lastStillValid() || alt >= last_.alternatives.size()) return;
    const std::string chosen = last_.alternatives[alt];
    for (size_t i = 0, n = utf8::length(last_.text); i < n; i++) out.push_back({TextEvent::Backspace, ""});
    out.push_back({TextEvent::Insert, chosen});

    // Learn: the word itself, and (when the reading lines up character for
    // character) how this user writes the letters that were misread.
    if (learn_) rec_.lexicon().learnText(chosen);
    std::string compact;
    for (char c : chosen) if (c != ' ') compact += c;
    if (learn_ && compact.size() == last_.chars.size()) {
        for (size_t i = 0; i < compact.size(); i++) {
            const std::string want(1, compact[i]);
            if (want == last_.chars[i]) continue;
            // A case change is about capitalizing, not about how the letter
            // looks: don't teach "this capital B shape is a b".
            const std::string& had = last_.chars[i];
            if (had.size() == 1 && tolower((unsigned char)had[0]) == tolower((unsigned char)compact[i])) continue;
            std::vector<hw::Stroke> sample;
            for (int si : last_.groups[i].strokes) sample.push_back(last_.strokes[si]);
            rec_.addSample(want, sample);
        }
    }
    if (compact.size() == last_.chars.size())
        for (size_t i = 0; i < compact.size(); i++) last_.chars[i] = std::string(1, compact[i]);
    if (learn_) hwstore::markDirty();

    last_.alternatives[alt] = last_.text;
    last_.text = chosen;
    sound::play(Sfx::Toggle);
}

void HandwritingIM::layoutCandidates(Gfx* g)
{
    candX_.clear();
    candW_.clear();
    if (!lastStillValid()) return;
    float x = kCandX;
    for (const std::string& a : last_.alternatives) {
        const float tw = g ? g->textWidth(a.c_str(), 0.5f) : 8.0f * a.size();
        const float w = std::min(kCandW, std::max(40.0f, tw + 18));
        if (x + w > kCandX + kCandW) break;
        candX_.push_back(x);
        candW_.push_back(w);
        x += w + 4;
    }
}

int HandwritingIM::candidateAt(float x) const
{
    for (size_t i = 0; i < candX_.size(); i++)
        if (x >= candX_[i] && x < candX_[i] + candW_[i]) return (int)i;
    return -1;
}

void HandwritingIM::update(const Input& in, float dt, std::vector<TextEvent>& out)
{
    if (readNext_) commit(out);

    // --- pad ---------------------------------------------------------------
    if (in.touchDown && in.startedIn(kPadX, kPadY, kPadW, kPadH)) {
        drawing_ = true;
        ink_.push_back({{in.x + pan_, (float)in.y}});
    }
    if (drawing_ && in.touching && !ink_.empty()) {
        const float x = in.x + pan_, y = std::min(std::max((float)in.y, kPadY), kPadY + kPadH);
        const hw::P& p = ink_.back().back();
        if (std::fabs(p.x - x) + std::fabs(p.y - y) >= 1.0f) ink_.back().push_back({x, y});
    }
    if (drawing_ && in.touchUp) {
        drawing_ = false;
        idle_ = 0;
        if (ink_.back().size() == 1) ink_.back().push_back({ink_.back()[0].x + 0.6f, ink_.back()[0].y + 0.6f});   // a dot
        float right = 0;
        for (const auto& s : ink_)
            for (const hw::P& p : s) right = std::max(right, p.x);
        if (right - pan_ > kPanEdge) panTarget_ = right - kPanTo;
    }
    pan_ += (panTarget_ - pan_) * std::min(1.0f, dt * 12);
    if (!drawing_ && !ink_.empty()) {
        idle_ += dt;
        if (idle_ >= kCommitDelay && !readNext_ && !debugFlag("/hold")) readNext_ = true;   // runs next frame, after "Reading" is shown
    }

    // --- suggestions -------------------------------------------------------
    candHeld_ = -1;
    if (in.holdingIn(kCandX, kCandY, kCandW, kCandH)) candHeld_ = candidateAt(in.x);
    if (in.tap && in.startedIn(kCandX, kCandY, kCandW, kCandH)) {
        const int c = candidateAt(in.x);
        if (c >= 0) choose((size_t)c, out);
    }

    // --- buttons -----------------------------------------------------------
    btnHeld_ = in.holdingIn(kSpaceX, kBtnY, kSpaceW, kBtnH) ? 0 : in.holdingIn(kDelX, kBtnY, kDelW, kBtnH) ? 1
             : in.holdingIn(kEnterX, kBtnY, kEnterW, kBtnH) ? 2 : -1;
    if (in.tappedIn(kSpaceX, kBtnY, kSpaceW, kBtnH)) {
        commit(out);
        out.push_back({TextEvent::Insert, " "});
        sound::play(Sfx::Tap);
    }
    if (in.tappedIn(kEnterX, kBtnY, kEnterW, kBtnH)) {
        commit(out);
        out.push_back({TextEvent::Enter, ""});
        sound::play(Sfx::Tap);
    }
    if (in.touchDown && in.startedIn(kDelX, kBtnY, kDelW, kBtnH)) {
        if (!undoPending()) {
            out.push_back({TextEvent::Backspace, ""});
            sound::play(Sfx::Tap);
        }
        delHeld_ = delRepeat_ = 0;
    }
    if (btnHeld_ == 1) {   // holding Del repeats
        delHeld_ += dt;
        if (delHeld_ > 0.45f) {
            delRepeat_ += dt;
            while (delRepeat_ > 0.07f) {
                delRepeat_ -= 0.07f;
                if (!undoPending()) out.push_back({TextEvent::Backspace, ""});
            }
        }
    }
}

void HandwritingIM::draw(Gfx& g)
{
    // Suggestions
    layoutCandidates(&g);
    if (!candX_.empty()) {
        for (size_t i = 0; i < candX_.size(); i++)
            drawChip(g, candX_[i], kCandY, candW_[i], kCandH, last_.alternatives[i].c_str(), false, candHeld_ == (int)i,
                     kAccentDeep);
    } else if (ink_.empty()) {
        if (!hasLast_)
            g.text("Fixes appear here", kCandX + kCandW * 0.5f, kCandY + (kCandH - g.lineHeight(0.42f)) * 0.5f, 0.42f,
                   kInkSoft, Align::Center);
    }

    // Pad
    g.roundRect(kPadX, kPadY + 1.5f, kPadW, kPadH, 9, kShadow);
    g.roundRect(kPadX, kPadY, kPadW, kPadH, 9, ui(kWhite));
    g.clip(kPadX, kPadY, kPadW, kPadH);
    const u32 guide = lerp(kAccent, ui(kWhite), 0.55f);
    g.rect(kPadX + 8, kBaseline, kPadW - 16, 1.5f, guide);
    for (float x = kPadX + 8; x < kPadX + kPadW - 8; x += 10)   // x-height, dashed
        g.rect(x, kBaseline - kXHeight, 5, 1, lerp(kAccent, ui(kWhite), 0.75f));
    if (ink_.empty() && !hasLast_)
        g.text("Write here, the way you normally print", 160, kPadY + 22, 0.45f, kInkSoft, Align::Center);

    for (const auto& s : ink_) {
        if (s.size() == 1) {
            g.circle(s[0].x - pan_, s[0].y, 1.6f, kInk);
            continue;
        }
        for (size_t i = 1; i < s.size(); i++) {
            g.line(s[i - 1].x - pan_, s[i - 1].y, s[i].x - pan_, s[i].y, 2.6f, kInk);
            g.circle(s[i].x - pan_, s[i].y, 1.3f, kInk);   // round joints
        }
    }
    // Time left before the ink is read
    if (!drawing_ && !ink_.empty()) {
        const float f = readNext_ ? 1.0f : std::min(1.0f, idle_ / kCommitDelay);
        g.rect(kPadX + 8, kPadY + kPadH - 5, (kPadW - 16) * f, 2, lerp(kAccent, ui(kWhite), 0.3f));
        if (readNext_) g.text("Reading...", kPadX + kPadW - 10, kPadY + 6, 0.42f, kInkSoft, Align::Right);
    }
    g.unclip();

    // Buttons
    drawChip(g, kSpaceX, kBtnY, kSpaceW, kBtnH, "Space", false, btnHeld_ == 0, kAccentDeep);
    drawChip(g, kDelX, kBtnY, kDelW, kBtnH, ink_.empty() ? "Del" : "Undo", false, btnHeld_ == 1, kAccentDeep);
    drawChip(g, kEnterX, kBtnY, kEnterW, kBtnH, "Enter", true, btnHeld_ == 2, kAccentDeep);
}

} // namespace

std::unique_ptr<InputMethod> createHandwritingIM(bool learn)
{
    return std::make_unique<HandwritingIM>(learn);
}
