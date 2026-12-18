#include "apps/GeneratorScene.hpp"

#include <3ds.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <vector>

#include "apps/VaultMath.hpp"
#include "core/App.hpp"
#include "core/Clipboard.hpp"
#include "core/Crypto.hpp"
#include "core/DebugOpen.hpp"
#include "core/Input.hpp"
#include "core/Settings.hpp"
#include "core/Sound.hpp"
#include "ui/Focus.hpp"
#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"

using namespace theme;

namespace {
const u32 kAccentGen = hex(0x3D4A5C);
const u32 kDigitColor = hex(0x2B72D2);
const u32 kSymbolColor = hex(0xE0761C);

enum Btn {
    Seg0, Seg1, Minus, Plus, Letters, Digits, Symbols, Avoid, Sep0, Sep1, Sep2, Sep3, Sep4, Caps, Extra, Again, UseIt, CopyIt,
    kBtnCount
};
struct Rect { float x, y, w, h; };

std::vector<std::pair<Btn, Rect>> buttons(bool phrase, bool canUse)
{
    std::vector<std::pair<Btn, Rect>> b;
    b.push_back({Seg0, {44, 6, 135, 26}});
    b.push_back({Seg1, {179, 6, 135, 26}});
    b.push_back({Minus, {150, 44, 44, 30}});
    b.push_back({Plus, {262, 44, 44, 30}});
    if (!phrase) {
        b.push_back({Letters, {8, 84, 148, 30}});
        b.push_back({Digits, {164, 84, 148, 30}});
        b.push_back({Symbols, {8, 120, 148, 30}});
        b.push_back({Avoid, {164, 120, 148, 30}});
    } else {
        for (int i = 0; i < pwgen::kSeparatorCount; i++) b.push_back({(Btn)(Sep0 + i), {96.0f + i * 44, 84, 40, 30}});
        b.push_back({Caps, {8, 120, 148, 30}});
        b.push_back({Extra, {164, 120, 148, 30}});
    }
    if (canUse) {
        b.push_back({Again, {8, 196, 96, 36}});
        b.push_back({CopyIt, {112, 196, 96, 36}});
        b.push_back({UseIt, {216, 196, 96, 36}});
    } else {
        b.push_back({Again, {8, 196, 148, 36}});
        b.push_back({CopyIt, {164, 196, 148, 36}});
    }
    return b;
}

pwgen::Options randomOptions()
{
    const Settings& s = settings();
    pwgen::Options o;
    o.length = std::clamp(s.genLength, pwgen::kMinLength, pwgen::kMaxLength);
    o.letters = s.genLetters;
    o.digits = s.genDigits;
    o.symbols = s.genSymbols;
    o.avoidLookAlike = s.genAvoid;
    return o;
}

pwgen::PhraseOptions phraseOptions()
{
    const Settings& s = settings();
    pwgen::PhraseOptions o;
    o.words = std::clamp(s.phraseWords, pwgen::kMinWords, pwgen::kMaxWords);
    o.separator = std::clamp(s.phraseSep, 0, pwgen::kSeparatorCount - 1);
    o.capitalize = s.phraseCaps;
    o.addExtra = s.phraseExtra;
    return o;
}

} // namespace

const std::vector<std::string>& passphraseWords()
{
    static std::vector<std::string> words;
    static bool loaded = false;
    if (loaded) return words;
    loaded = true;
    if (FILE* f = fopen("romfs:/eff_large_wordlist.txt", "rb")) {
        char line[64];
        while (fgets(line, sizeof line, f)) {
            std::string w = line;
            while (!w.empty() && (w.back() == '\n' || w.back() == '\r' || w.back() == ' ')) w.pop_back();
            if (!w.empty()) words.push_back(w);
        }
        fclose(f);
    }
    return words;
}

float drawSecretText(Gfx& g, const std::string& s, float x, float y, float w, float scale, bool center)
{
    // Fixed cells, as wide as the widest character, so nothing shifts and
    // each character stands alone.
    const float cell = g.textWidth("W", scale) + 2 * scale;
    const float lh = g.lineHeight(scale) + 6 * scale;
    const int perRow = std::max(1, (int)(w / cell));
    const int n = (int)s.size();
    // Rows break after a separator (or before a capital that follows a small
    // letter) when one is in the second half of the row, so a passphrase's
    // words aren't split; otherwise the row is filled.
    std::vector<std::pair<int, int>> lines;
    for (int from = 0; from < n;) {
        int count = std::min(perRow, n - from);
        if (from + count < n) {
            for (int k = count; k > perRow / 2; k--) {
                const unsigned char a = (unsigned char)s[from + k - 1], b = (unsigned char)s[from + k];
                if (!isalnum(a) || (islower(a) && isupper(b))) { count = k; break; }
            }
        }
        lines.push_back({from, count});
        from += count;
    }
    if (lines.empty()) lines.push_back({0, 0});
    const int rows = (int)lines.size();
    for (int r = 0; r < rows; r++) {
        const int from = lines[r].first, count = lines[r].second;
        const float rowW = count * cell;
        float cx = center ? x + (w - rowW) * 0.5f : x;
        for (int i = 0; i < count; i++) {
            const unsigned char c = (unsigned char)s[from + i];
            const char str[2] = {(char)c, 0};
            const u32 col = isdigit(c) ? kDigitColor : isalpha(c) ? kInk : kSymbolColor;
            const float cy = y + r * lh;
            if (c == ' ') g.rect(cx + cell * 0.2f, cy + lh * 0.62f, cell * 0.6f, 1.5f, inkA(0x50));   // a visible space
            g.text(str, cx + cell * 0.5f, cy, scale, col, Align::Center);
            if (isupper(c)) g.rect(cx + cell * 0.18f, cy + g.lineHeight(scale) * 0.98f, cell * 0.64f, std::max(1.5f, 2.5f * scale), fade(kInk, 0.55f));
            cx += cell;
        }
    }
    return y + rows * lh;
}

GeneratorScene::GeneratorScene(Use onUse) : onUse_(std::move(onUse))
{
    generate();
}

GeneratorScene::~GeneratorScene() { secmem::requestScrub(); }   // value_ wipes itself; the glyph buffers too

double GeneratorScene::bits() const
{
    if (settings().genMode == 1) return pwgen::passphraseEntropy(phraseOptions(), passphraseWords().size());
    return pwgen::entropy(randomOptions());
}

void GeneratorScene::generate()
{
    value_.wipe();
    error_.clear();
    const pwgen::ByteSource rnd = [](uint8_t* b, size_t n) { return crypto::secureRandom(b, n); };
    bool ok;
    if (settings().genMode == 1) {
        if (passphraseWords().empty()) { error_ = "The word list is missing"; return; }
        ok = pwgen::passphrase(phraseOptions(), passphraseWords(), rnd, value_);
    } else {
        const pwgen::Options o = randomOptions();
        if (pwgen::classes(o).empty()) { error_ = "Pick at least one kind of character"; return; }
        ok = pwgen::generate(o, rnd, value_);
    }
    if (!ok) { value_.wipe(); error_ = "No secure random numbers available"; }
}

void GeneratorScene::update(App& app, const Input& in, float)
{
    const bool backTap = back_.update(in);
    Settings& s = settings();
    const bool phrase = s.genMode == 1;
    const auto btns = buttons(phrase, (bool)onUse_);
    held_ = -1;
    int tapped = -1;
    for (const auto& b : btns) {
        if (in.holdingIn(b.second.x, b.second.y, b.second.w, b.second.h)) held_ = b.first;
        if (in.tappedIn(b.second.x, b.second.y, b.second.w, b.second.h)) tapped = b.first;
    }
    if (in.pressed(KEY_X)) tapped = Again;
    if (in.pressed(KEY_Y)) tapped = CopyIt;
    if (in.pressed(KEY_L)) tapped = Minus;
    if (in.pressed(KEY_R)) tapped = Plus;
    if (tapped < 0) {
        if (in.pressed(KEY_B) || backTap) { sound::play(Sfx::Close); app.pop(); }
        return;
    }
    bool changed = true;
    switch ((Btn)tapped) {
    case Seg0: s.genMode = 0; break;
    case Seg1: s.genMode = 1; break;
    case Minus:
        if (phrase) s.phraseWords = std::max(pwgen::kMinWords, s.phraseWords - 1);
        else s.genLength = std::max(pwgen::kMinLength, s.genLength - (s.genLength > 32 ? 4 : 1));
        break;
    case Plus:
        if (phrase) s.phraseWords = std::min(pwgen::kMaxWords, s.phraseWords + 1);
        else s.genLength = std::min(pwgen::kMaxLength, s.genLength + (s.genLength >= 32 ? 4 : 1));
        break;
    case Letters: s.genLetters = !s.genLetters; break;
    case Digits: s.genDigits = !s.genDigits; break;
    case Symbols: s.genSymbols = !s.genSymbols; break;
    case Avoid: s.genAvoid = !s.genAvoid; break;
    case Sep0: case Sep1: case Sep2: case Sep3: case Sep4: s.phraseSep = tapped - Sep0; break;
    case Caps: s.phraseCaps = !s.phraseCaps; break;
    case Extra: s.phraseExtra = !s.phraseExtra; break;
    case Again: changed = false; break;
    case CopyIt:
        if (value_.empty()) { sound::play(Sfx::Error); return; }
        clipboard::set(value_, true);   // a secret: cleared after 60 seconds
        sound::play(Sfx::Success);
        app.toast("Password copied. It's cleared in 60 seconds.");
        return;
    case UseIt:
        if (!value_.empty() && onUse_) {
            const SecureString v = value_;
            sound::play(Sfx::Success);
            app.pop();
            onUse_(app, v);
        }
        return;
    default: return;
    }
    if (changed && !debugDemo()) s.save();   // only the options: never the password
    sound::play(changed ? Sfx::Toggle : Sfx::Tap);
    generate();
}

void GeneratorScene::drawTop(Gfx& g)
{
    g.setDepth(depth::kPanel);
    drawPanel(g, 14, 28, 372, 204);
    g.setDepth(depth::kContent);
    const bool phrase = settings().genMode == 1;
    g.text(phrase ? "Passphrase" : "Random password", 30, 38, 0.5f, kInkSoft);
    if (!error_.empty()) {
        g.text(error_.c_str(), 200, 100, 0.55f, kDanger, Align::Center);
    } else {
        const float scale = value_.size() > 48 ? 0.55f : value_.size() > 24 ? 0.68f : 0.85f;
        g.setDepth(depth::kHero);
        drawSecretText(g, value_, 26, 64, 348, scale, true);
        g.setDepth(depth::kContent);
    }
    // Entropy: from the actual character set or list size.
    const double b = bits();
    char buf[96];
    snprintf(buf, sizeof buf, "About %.0f bits of entropy: %s", b, pwgen::entropyLabel(b));
    const u32 col = b < 45 ? kDanger : b < 60 ? hex(0xE0A11B) : kGood;
    g.roundRect(30, 178, 340, 6, 3, inkA(0x18));
    g.roundRect(30, 178, (float)std::min(340.0, 340 * b / 128), 6, 3, col);
    g.text(buf, 30, 188, 0.46f, kInk);
    g.text(phrase ? "Words from the EFF large wordlist (7,776 words). Nothing is saved."
                  : "Blue: digits. Orange: symbols. Underlined: capitals. Nothing is saved.",
           30, 208, 0.38f, kInkSoft);
}

void GeneratorScene::drawBottom(Gfx& g)
{
    back_.draw(g);
    const Settings& s = settings();
    const bool phrase = s.genMode == 1;
    static const char* const kModes[] = {"Random", "Passphrase"};
    drawSegmented(g, 44, 6, 270, 26, kModes, 2, phrase ? 1 : 0, kAccentGen);
    focus::add(44, 6, 135, 26);
    focus::add(179, 6, 135, 26);

    char buf[32];
    g.text(phrase ? "Words" : "Length", 16, 50, 0.52f, kInk);
    snprintf(buf, sizeof buf, "%d", phrase ? std::clamp(s.phraseWords, pwgen::kMinWords, pwgen::kMaxWords)
                                           : std::clamp(s.genLength, pwgen::kMinLength, pwgen::kMaxLength));
    g.text(buf, 228, 50, 0.6f, kInk, Align::Center);
    const auto btns = buttons(phrase, (bool)onUse_);
    for (const auto& b : btns) {
        const Rect& r = b.second;
        const bool pressed = held_ == b.first;
        switch (b.first) {
        case Minus: drawButton(g, r.x, r.y, r.w, r.h, "-", pressed, kAccentGen); break;
        case Plus: drawButton(g, r.x, r.y, r.w, r.h, "+", pressed, kAccentGen); break;
        case Letters: drawChip(g, r.x, r.y, r.w, r.h, "Letters", s.genLetters, pressed, kAccentGen); break;
        case Digits: drawChip(g, r.x, r.y, r.w, r.h, "Digits", s.genDigits, pressed, kAccentGen); break;
        case Symbols: drawChip(g, r.x, r.y, r.w, r.h, "Symbols", s.genSymbols, pressed, kAccentGen); break;
        case Avoid: drawChip(g, r.x, r.y, r.w, r.h, "No look-alikes", s.genAvoid, pressed, kAccentGen); break;
        case Sep0: case Sep1: case Sep2: case Sep3: case Sep4: {
            const int i = b.first - Sep0;
            drawChip(g, r.x, r.y, r.w, r.h, pwgen::kSeparatorNames[i], s.phraseSep == i, pressed, kAccentGen);
            break;
        }
        case Caps: drawChip(g, r.x, r.y, r.w, r.h, "Capitals", s.phraseCaps, pressed, kAccentGen); break;
        case Extra: drawChip(g, r.x, r.y, r.w, r.h, "Add 1 digit/symbol", s.phraseExtra, pressed, kAccentGen); break;
        case Again: drawButton(g, r.x, r.y, r.w, r.h, onUse_ ? "Again" : "Generate again", pressed, kAccentGen); break;
        case CopyIt: drawButton(g, r.x, r.y, r.w, r.h, "Copy", pressed, kAccentGen); break;
        case UseIt: drawButton(g, r.x, r.y, r.w, r.h, "Use this", pressed, kGood); break;
        default: break;
        }
        if (b.first != Seg0 && b.first != Seg1) focus::add(r.x, r.y, r.w, r.h);
    }
    if (phrase) g.text("Between", 16, 90, 0.46f, kInkSoft);
    g.text(onUse_ ? " Again    Copy   L/R Fewer/more" : " Again    Copy   L/R Fewer/more   Not saved anywhere",
           160, 166, 0.4f, kInkSoft, Align::Center);
}
