#include "apps/CalculatorScene.hpp"

#include <3ds.h>
#include <algorithm>
#include <cmath>
#include <cstring>

#include "apps/CalcEngine.hpp"
#include "core/App.hpp"
#include "core/DebugOpen.hpp"
#include "core/Json.hpp"
#include "core/Sound.hpp"
#include "core/Storage.hpp"
#include "scenes/ActionSheetScene.hpp"
#include "ui/Focus.hpp"
#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"
#include "ui/TopScroll.hpp"
#include "ui/Widgets.hpp"

using namespace theme;

namespace {

const u32 kAccentCalc = hex(0x46536A);
const u32 kOpColor = hex(0xF0A030);
constexpr int kCols = 5, kRows = 6;
// Whole-pixel keys (60 x 31) so edges and symbols stay sharp.
constexpr float kPadX = 4, kPadY = 36, kGap = 3;   // back button and mode chips above the keys
constexpr float kKeyW = (320 - 2 * kPadX - (kCols - 1) * kGap) / kCols;
constexpr float kKeyH = 31;
static_assert(kKeyW == 60, "keys should be whole pixels");
// Mode chips beside the back button: touch twins of L (2nd) and R (DEG/RAD).
constexpr float kChipY = 6, kChipH = 26;
constexpr float kSecondX = 44, kSecondW = 64;
constexpr float kAngleX = 114, kAngleW = 64;
constexpr float kStickX = 184, kStickW = 72;   // Circle Pad typing on/off (SELECT)
constexpr float kModesX = 262, kModesW = 54;   // Standard: the list of modes
constexpr float kModeX = 44, kModeW = 134;     // other modes: their name, opens the list
constexpr float kResetX = 262, kResetW = 54;   // other modes: fields back to their defaults

// The key that types `digit` (0-9), or "." for -1.
int keyFor(int digit);
constexpr size_t kMaxTape = 50;
const char* const kFile = "calculator.json";

enum Kind { Digit, Op, Func, Const, Clear, Delete, Equals, Paren };

struct Key {
    const char* label;
    const char* token;
    Kind kind;
    const char* label2 = nullptr;   // second function (hold L)
    const char* token2 = nullptr;
};

// The system font has no U+2212 minus or U+221A root, so minus is ASCII and
// square root is written "sqrt(". Operator keys draw their symbols as shapes.
const Key kKeys[kRows * kCols] = {
    {"sin", "sin(", Func, "asin", "asin("}, {"cos", "cos(", Func, "acos", "acos("},
    {"tan", "tan(", Func, "atan", "atan("}, {"ln", "ln(", Func, "e", "e"},
    {"log", "log(", Func, "10^x", "10^"},
    {"C", "", Clear}, {"(", "(", Paren}, {")", ")", Paren}, {"x^y", "^", Op, "x²", "^2"}, {"÷", "÷", Op},
    {"7", "7", Digit}, {"8", "8", Digit}, {"9", "9", Digit}, {"sqrt", "sqrt(", Func}, {"×", "×", Op},
    {"4", "4", Digit}, {"5", "5", Digit}, {"6", "6", Digit}, {"%", "%", Op}, {"-", "-", Op},
    {"1", "1", Digit}, {"2", "2", Digit}, {"3", "3", Digit}, {"π", "π", Const}, {"+", "+", Op},
    {"Ans", "Ans", Const}, {"0", "0", Digit}, {".", ".", Digit}, {"Del", "", Delete}, {"=", "", Equals},
};

constexpr int kDelKey = 28;

// Crisp symbols for keys whose font glyphs are tiny or missing. Everything
// is laid out on whole pixels around the pixel at (px, py), which is the
// key's center rounded, so strokes are 3 px wide and perfectly symmetric.
bool drawOpSymbol(Gfx& g, const char* label, float cx, float cy, u32 color)
{
    const float px = std::floor(cx), py = std::floor(cy);
    const float mx = px + 0.5f, my = py + 0.5f;   // the center pixel's middle
    const float r = 7, t = 3;                      // arms reach 7 px from the center pixel
    auto hbar = [&](float y) { g.rect(px - r, y - 1, 2 * r + 1, t, color); };
    if (!strcmp(label, "+")) {
        hbar(py);
        g.rect(px - 1, py - r, t, 2 * r + 1, color);
    } else if (!strcmp(label, "-")) {
        hbar(py);
    } else if (!strcmp(label, "×")) {
        const float d = 5.2f;
        g.line(mx - d, my - d, mx + d, my + d, t, color);
        g.line(mx - d, my + d, mx + d, my - d, t, color);
    } else if (!strcmp(label, "÷")) {
        hbar(py);
        g.circle(mx, my - 5.5f, 2.0f, color);
        g.circle(mx, my + 5.5f, 2.0f, color);
    } else if (!strcmp(label, "=")) {
        hbar(py - 3);
        hbar(py + 3);
    } else if (!strcmp(label, "sqrt")) {
        // Radical sign over an x: tick, down stroke, up stroke, overbar.
        const float x0 = px - 11, base = py + 6, top = py - 7;
        g.line(x0, py + 1, x0 + 3, py - 0.5f, 2, color);
        g.line(x0 + 3, py - 0.5f, x0 + 7, base, 2, color);
        g.line(x0 + 7, base, x0 + 12, top + 1, 2, color);
        g.rect(x0 + 11, top, 13, 2, color);
        g.text("x", x0 + 18, top + 2, 0.5f, color, Align::Center);
    } else if (!strcmp(label, "Del")) {
        // Backspace key: an arrow-shaped tag with an x cut through it.
        const float l = px - 11, rgt = px + 10, h = 7;
        g.rect(l + 6, py - h, rgt - l - 6, 2, color);
        g.rect(l + 6, py + h - 1, rgt - l - 6, 2, color);
        g.rect(rgt - 1, py - h, 2, 2 * h + 1, color);
        g.line(l + 7, py - h + 1, l, my, 2, color);
        g.line(l, my, l + 7, py + h, 2, color);
        const float xc = px + 3, k = 3.2f;
        g.line(xc - k, my - k, xc + k, my + k, 2, color);
        g.line(xc - k, my + k, xc + k, my - k, 2, color);
    } else {
        return false;
    }
    return true;
}

// "x^y", "x²" and "10^x" as a base with a raised exponent.
bool drawPowerLabel(Gfx& g, const char* label, float cx, float cy, u32 color)
{
    const char* base; const char* exp;
    if (!strcmp(label, "x^y")) { base = "x"; exp = "y"; }
    else if (!strcmp(label, "x²")) { base = "x"; exp = "2"; }
    else if (!strcmp(label, "10^x")) { base = "10"; exp = "x"; }
    else return false;
    const float bs = 0.6f, es = 0.42f;
    const float bw = g.textWidth(base, bs), ew = g.textWidth(exp, es);
    const float x = std::round(cx - (bw + ew + 1) * 0.5f);
    const float y = std::round(cy - g.lineHeight(bs) * 0.5f);
    g.text(base, x, y, bs, color);
    g.text(exp, x + bw + 1, y - 3, es, color);
    return true;
}

int keyFor(int digit)
{
    const char want[2] = {digit < 0 ? '.' : (char)('0' + digit), 0};
    for (int i = 0; i < kRows * kCols; i++)
        if (!strcmp(kKeys[i].token, want)) return i;
    return -1;
}

int opKey(const char* token)
{
    for (int i = 0; i < kRows * kCols; i++)
        if (kKeys[i].kind == Op && !strcmp(kKeys[i].token, token)) return i;
    return -1;
}

void keyRect(int i, float& x, float& y)
{
    x = kPadX + (i % kCols) * (kKeyW + kGap);
    y = kPadY + (i / kCols) * (kKeyH + kGap);
}

// Results like "1.5e+12" become "1.5×10^12" so they read back correctly
// ("e" means Euler's number in expressions).
std::string toExpression(const std::string& formatted)
{
    size_t e = formatted.find('e');
    if (e == std::string::npos) return formatted;
    std::string exp = formatted.substr(e + 1);
    if (!exp.empty() && exp[0] == '+') exp = exp.substr(1);
    return "(" + formatted.substr(0, e) + "×10^" + exp + ")";
}

} // namespace

bool drawCalcKeySymbol(Gfx& g, const char* label, float cx, float cy, u32 color)
{
    return drawOpSymbol(g, label, cx, cy, color);
}

CalculatorScene::CalculatorScene()
{
    tapeList_.setBounds(24, 26, 352, 122);
    tapeList_.setRowHeight(40);
    tapeList_.setDpadOnly(true);   // the D-pad is the keypad highlight; the Circle Pad scrolls the tape
    load();
    if (debugFlag("/stick")) stick_.setOn(true);   // screenshots
    for (int m = 1; m < CalcModesView::kModes; m++)   // "/tip", "/units"...
        if (debugFlag((std::string("/") + CalcModesView::key(m)).c_str())) modes_.setMode(m);
    if (debugDemo()) {
        for (const char* t : {"2", "×", "(", "3", "+", "4", ")", "-", "sqrt(", "9", ")"}) tokens_.push_back(t);
        evaluateNow();
        for (const char* t : {"sin(", "3", "0", ")", "+", "π", "^2", "÷", "4"}) tokens_.push_back(t);
    }
}

CalculatorScene::~CalculatorScene()
{
    // Closed before the tape arrived: merge it first so saving can't drop it.
    if (loading_) {
        loading_->wait();
        if (loading_->ok()) applyLoaded(loading_->text());
    }
    save();
}

void CalculatorScene::load()
{
    loading_ = storage::readAsync(storage::path(kFile));
}

// The saved tape goes before anything worked out while it was loading.
void CalculatorScene::applyLoaded(const std::string& text)
{
    json_error_t err;
    json::Ref root(json_loadb(text.data(), text.size(), 0, &err));
    if (!root) return;
    const bool untouched = tape_.empty() && tokens_.empty();
    modes_.load(json_object_get(root.get(), "modes"), untouched);
    if (untouched) {
        degrees_ = json::boolean(root.get(), "degrees", true);
        ans_ = json::real(root.get(), "ans", 0);
    }
    std::vector<TapeLine> saved;
    size_t i;
    json_t* v;
    json_array_foreach(json_object_get(root.get(), "tape"), i, v) {
        saved.push_back({json::str(v, "expr"), json::str(v, "result"), json::real(v, "value")});
    }
    tape_.insert(tape_.begin(), saved.begin(), saved.end());
    if (tape_.size() > kMaxTape) tape_.erase(tape_.begin(), tape_.end() - kMaxTape);
    tapeList_.setCount((int)tape_.size());
    tapeList_.setSelected((int)tape_.size() - 1);
}

void CalculatorScene::save() const
{
    json::Ref root(json_object());
    json::set(root.get(), "degrees", degrees_);
    json::set(root.get(), "ans", ans_);
    json_t* arr = json_array();
    for (const TapeLine& l : tape_) {
        json_t* o = json_object();
        json::set(o, "expr", l.expr);
        json::set(o, "result", l.result);
        json::set(o, "value", l.value);
        json_array_append_new(arr, o);
    }
    json_object_set_new(root.get(), "tape", arr);
    json_object_set_new(root.get(), "modes", modes_.save());
    json::save(storage::path(kFile), root.get());
}

std::string CalculatorScene::expression() const
{
    std::string s;
    for (const std::string& t : tokens_) s += t;
    return s;
}

void CalculatorScene::insert(const std::string& token, bool isOperator)
{
    if (justEvaluated_) {
        tokens_.clear();
        // An operator continues from the last answer; anything else starts fresh.
        if (isOperator) tokens_.push_back("Ans");
        justEvaluated_ = false;
    }
    error_.clear();
    if (tokens_.size() < 120) tokens_.push_back(token);
}

void CalculatorScene::evaluateNow()
{
    const std::string expr = expression();
    if (expr.empty()) return;
    calc::Result r = calc::evaluate(expr, ans_, degrees_);
    if (!r.ok) {
        error_ = r.error;
        sound::play(Sfx::Error);
        return;
    }
    ans_ = r.value;
    tape_.push_back({expr, calc::format(r.value), r.value});
    if (tape_.size() > kMaxTape) tape_.erase(tape_.begin());
    tapeList_.setCount((int)tape_.size());
    tapeList_.setSelected((int)tape_.size() - 1);
    justEvaluated_ = true;
    sound::play(Sfx::Success);
}

void CalculatorScene::press(int i, bool second)
{
    const Key& k = kKeys[i];
    const char* token = (second && k.token2) ? k.token2 : k.token;
    switch (k.kind) {
    case Clear:
        if (tokens_.empty() && !justEvaluated_) {   // second C clears the tape
            tape_.clear();
            tapeList_.setCount(0);
        }
        tokens_.clear();
        error_.clear();
        justEvaluated_ = false;
        break;
    case Delete:
        if (justEvaluated_) { tokens_.clear(); justEvaluated_ = false; }
        else if (!tokens_.empty()) tokens_.pop_back();
        error_.clear();
        break;
    case Equals:
        evaluateNow();
        return;
    case Op:
        insert(token, true);
        break;
    default:
        insert(token, false);
        break;
    }
    sound::play(Sfx::Tap);
}

void CalculatorScene::update(App& app, const Input& input, float dt)
{
    if (loading_ && loading_->ready()) {
        if (loading_->ok()) applyLoaded(loading_->text());
        loading_.reset();
    }

    // Circle Pad typing: SELECT or the Stick chip. While it's on, the stick
    // points at a digit (5 at rest) and the buttons type: A the digit, X 0,
    // L the point, D-pad + - × ÷, R equals, Y delete, B turns it off.
    stickHeld_ = input.holdingIn(kStickX, kChipY, kStickW, kChipH);
    if (input.pressed(KEY_SELECT) || input.tappedIn(kStickX, kChipY, kStickW, kChipH)) {
        stick_.toggle();
        sound::play(Sfx::Toggle);
        app.toast(stick_.on() ? " typing: point at a digit, press " : " typing off");
    }
    if (modes_.mode() != CalcModesView::Standard) {
        updateMode(app, input);
        return;
    }
    Input in = input;
    if (stick_.on()) {
        const int digit = stick_.update();
        StickPad::mask(in);
        auto type = [&](int key) { if (key >= 0) press(key, false); };
        if (in.pressed(KEY_A)) type(keyFor(digit));
        if (in.pressed(KEY_X)) type(keyFor(0));
        if (in.pressed(KEY_L)) type(keyFor(-1));
        if (in.repeated(KEY_DUP)) type(opKey("+"));
        if (in.repeated(KEY_DDOWN)) type(opKey("-"));
        if (in.repeated(KEY_DLEFT)) type(opKey("×"));
        if (in.repeated(KEY_DRIGHT)) type(opKey("÷"));
        if (in.pressed(KEY_R)) evaluateNow();
        if (in.pressed(KEY_B)) {
            stick_.setOn(false);
            sound::play(Sfx::Toggle);
        }
        // Those buttons mean something else here: hide them from the rest.
        const u32 used = KEY_A | KEY_X | KEY_L | KEY_R | KEY_B | KEY_DUP | KEY_DDOWN | KEY_DLEFT | KEY_DRIGHT;
        in.down &= ~used;
        in.held &= ~used;
        in.repeat &= ~used;
    }
    const bool backTap = back_.update(in);
    second_ = (in.held & KEY_L) != 0 || secondLatch_;
    tapeList_.update(in, dt, ListView::kDpad, false);
    if (!stick_.on()) tapeList_.scrollBy(TopScroll::stickSpeed() * dt);
    // The stick's number pad sits at the tape's left: keep the tape beside it.
    if (stick_.on()) tapeList_.setBounds(200, 26, 176, 122);
    else tapeList_.setBounds(24, 26, 352, 122);

    held_ = -1;
    for (int i = 0; i < kRows * kCols; i++) {
        float x, y;
        keyRect(i, x, y);
        if (in.holdingIn(x, y, kKeyW, kKeyH)) held_ = i;
        if (in.tappedIn(x, y, kKeyW, kKeyH)) {
            press(i, second_);
            secondLatch_ = false;   // like a real calculator's 2nd key: one use
        }
    }
    secondHeld_ = in.holdingIn(kSecondX, kChipY, kSecondW, kChipH);
    angleHeld_ = in.holdingIn(kAngleX, kChipY, kAngleW, kChipH);
    if (in.tappedIn(kSecondX, kChipY, kSecondW, kChipH)) {
        secondLatch_ = !secondLatch_;
        sound::play(Sfx::Toggle);
    }
    const bool angleTap = in.tappedIn(kAngleX, kChipY, kAngleW, kChipH);
    modeHeld_ = in.holdingIn(kModesX, kChipY, kModesW, kChipH);
    if (in.tappedIn(kModesX, kChipY, kModesW, kChipH)) {
        chooseMode(app);
        return;
    }

    if (in.pressed(KEY_A)) evaluateNow();
    if (in.pressed(KEY_R) || angleTap) {
        degrees_ = !degrees_;
        sound::play(Sfx::Toggle);
        app.toast(degrees_ ? "Degrees" : "Radians");
    }
    if (in.pressed(KEY_X) && !tape_.empty()) {   // reuse the selected tape result
        insert(toExpression(tape_[tapeList_.selected()].result), false);
        sound::play(Sfx::Tap);
    }
    if (in.pressed(KEY_Y)) press(kDelKey, false);
    if ((in.pressed(KEY_B) || backTap)) {
        sound::play(Sfx::Close);
        app.pop();
    }
}

void CalculatorScene::chooseMode(App& app)
{
    std::vector<std::string> names;
    for (int m = 0; m < CalcModesView::kModes; m++) names.push_back(CalcModesView::name(m));
    sound::play(Sfx::Open);
    app.push(std::make_unique<ActionSheetScene>("Calculator", names, modes_.mode(), [this](App&, int pick) {
        if (pick >= 0) modes_.setMode(pick);
    }));
}

void CalculatorScene::stepMode(App& app, int step)
{
    modes_.setMode((modes_.mode() + step + CalcModesView::kModes) % CalcModesView::kModes);
    sound::play(Sfx::Toggle);
    app.toast(CalcModesView::name(modes_.mode()));
}

// Tip, discount, percent, units, dates and loans. The Circle Pad typing works
// as in Standard (SELECT, handled before this); B turns it off.
void CalculatorScene::updateMode(App& app, const Input& input)
{
    Input in = input;
    if (stick_.on()) {
        const int digit = stick_.update();
        StickPad::mask(in);
        const u32 used = modes_.stickKeys(in, digit) | KEY_B;
        if (in.pressed(KEY_B)) {
            stick_.setOn(false);
            sound::play(Sfx::Toggle);
        }
        in.down &= ~used;
        in.held &= ~used;
        in.repeat &= ~used;
    }
    const bool backTap = back_.update(in);
    modeHeld_ = in.holdingIn(kModeX, kChipY, kModeW, kChipH);
    resetHeld_ = in.holdingIn(kResetX, kChipY, kResetW, kChipH);
    if (in.tappedIn(kModeX, kChipY, kModeW, kChipH)) {
        chooseMode(app);
        return;
    }
    if (in.tappedIn(kResetX, kChipY, kResetW, kChipH)) {
        modes_.reset();
        sound::play(Sfx::Close);
    }
    if (in.pressed(KEY_L)) { stepMode(app, -1); return; }
    if (in.pressed(KEY_R)) { stepMode(app, 1); return; }
    modes_.update(app, in);
    if (in.pressed(KEY_B) || backTap) {
        sound::play(Sfx::Close);
        app.pop();
    }
}

void CalculatorScene::drawTop(Gfx& g)
{
    if (modes_.mode() != CalcModesView::Standard) {
        modes_.drawTop(g, stick_.on());
        return;
    }
    // Tape
    g.setDepth(depth::kPanel);
    drawPanel(g, 14, 24, 372, 128);
    g.setDepth(depth::kContent);
    if (tape_.empty()) {
        g.text(loading_ ? "Loading the tape..." : "Your calculations print here", 200, 78, 0.5f, kInkSoft, Align::Center);
    } else {
        tapeList_.draw(g, [&](Gfx& g, int i, float x, float y, float w, float h, bool sel) {
            const TapeLine& l = tape_[i];
            if (sel) g.roundRect(x, y + 1, w - 6, h - 2, 6, fade(kAccentCalc, 0.12f));
            g.text(l.expr.c_str(), x + w - 14, y + 2, 0.45f, kInkSoft, Align::Right);
            std::string r = "= " + l.result;
            g.text(r.c_str(), x + w - 14, y + 17, 0.62f, kInk, Align::Right);
            g.rect(x + 8, y + h - 1, w - 22, 1, inkA(0x10));
        });
    }

    // Current expression + live preview
    g.setDepth(depth::kPanel);
    drawPanel(g, 14, 158, 372, 76);
    g.setDepth(depth::kContent);
    g.text(degrees_ ? "DEG" : "RAD", 26, 164, 0.4f, kAccentCalc);
    if (second_) g.text("2nd", 60, 164, 0.4f, kOpColor);
    if (stick_.on()) {   // button prompts beside the tape
        g.setDepth(depth::kPanel);
        drawPanel(g, 22, 30, 172, 118);
        g.setDepth(depth::kContent);
        const float c1 = 34, c2 = 112;
        g.text("Typing with the Circle Pad", c1, 37, 0.42f, kAccentDeep);
        drawPrompt(g, c1, 58, "\uE077", "Point", kInk);
        drawPrompt(g, c2, 58, "\uE000", "Type", kInk);
        drawPrompt(g, c1, 79, "\uE002", "0", kInk);
        drawPrompt(g, c2, 79, "\uE003", "Delete", kInk);
        drawPrompt(g, c1, 100, "\uE004", ".", kInk);
        drawPrompt(g, c2, 100, "\uE005", "=", kInk);
        drawPrompt(g, c1, 121, "\uE006", "+ - \u00D7 \u00F7", kInk);
        drawPrompt(g, c2, 121, "\uE001", "Done", kInk);
    }

    std::string expr = expression();
    std::string big, small;
    u32 bigColor = kInk;
    if (justEvaluated_ && !tape_.empty()) {
        small = tape_.back().expr + " =";
        big = tape_.back().result;
    } else {
        big = expr.empty() ? "0" : expr;
        if (!error_.empty()) {
            small = error_;
        } else if (!expr.empty()) {
            calc::Result r = calc::evaluate(expr, ans_, degrees_);
            if (r.ok && expr != calc::format(r.value)) small = "= " + calc::format(r.value);
        }
    }

    // Shrink long expressions; if still too wide, show the end (clipped).
    const float maxW = 344;
    float scale = 0.95f;
    float w = g.textWidth(big.c_str(), scale);
    if (w > maxW) {
        scale = std::max(0.6f, scale * maxW / w);
        w = g.textWidth(big.c_str(), scale);
    }
    g.clip(24, 180, 352, 50);
    g.text(big.c_str(), 376, 222 - g.lineHeight(scale), scale, bigColor, Align::Right);
    g.unclip();
    g.text(small.c_str(), 376, 164, 0.48f, error_.empty() ? kInkSoft : kDanger, Align::Right);
}

void CalculatorScene::drawBottom(Gfx& g)
{
    back_.draw(g);
    if (modes_.mode() != CalcModesView::Standard) {
        drawChip(g, kModeX, kChipY, kModeW, kChipH, CalcModesView::name(modes_.mode()), false, modeHeld_, kAccentCalc);
        const float tx = kModeX + kModeW - 14, ty = kChipY + kChipH * 0.5f;   // "opens a list"
        g.tri(tx - 4, ty - 2, tx + 4, ty - 2, tx, ty + 3, kInkSoft);
        drawChip(g, kStickX, kChipY, kStickW, kChipH, "Stick", stick_.on(), stickHeld_, kAccentDeep);
        drawChip(g, kResetX, kChipY, kResetW, kChipH, "Reset", false, resetHeld_, kAccentCalc);
        modes_.drawBottom(g, stick_);
        return;
    }
    drawChip(g, kSecondX, kChipY, kSecondW, kChipH, "2nd", second_, secondHeld_, kOpColor);
    drawChip(g, kAngleX, kChipY, kAngleW, kChipH, degrees_ ? "DEG" : "RAD", false, angleHeld_, kAccentCalc);
    drawChip(g, kStickX, kChipY, kStickW, kChipH, "Stick", stick_.on(), stickHeld_, kAccentDeep);
    drawChip(g, kModesX, kChipY, kModesW, kChipH, "Modes", false, modeHeld_, kAccentCalc);
    for (int i = 0; i < kRows * kCols; i++) {
        const Key& k = kKeys[i];
        float x, y;
        keyRect(i, x, y);
        focus::add(x, y, kKeyW, kKeyH);
        const bool held = held_ == i;
        const float dy = held ? 1.5f : 0;
        u32 top, bot, ink = kInk;
        switch (k.kind) {
        case Op: top = lerp(kOpColor, kWhite, 0.2f); bot = kOpColor; ink = kWhite; break;
        case Equals: top = lerp(kAccent, kWhite, 0.2f); bot = kAccentDeep; ink = kWhite; break;
        case Clear: case Delete: top = ui(hex(0xE9EEF3)); bot = ui(hex(0xD3DCE5)); ink = kDanger; break;
        case Func: top = ui(hex(0xE4E9F2)); bot = ui(hex(0xCDD6E3)); ink = theme::g_dark ? hex(0x9FB4D6) : kAccentCalc; break;
        default: top = ui(hex(0xFFFFFF, 0xF4)); bot = ui(hex(0xEAF0F5, 0xF4)); break;
        }
        if (held) { top = lerp(top, kInk, 0.12f); bot = lerp(bot, kInk, 0.12f); }
        if (stick_.on() && i == keyFor(stick_.digit()))   // the digit the stick points at
            g.roundRect(x - 2, y - 2, kKeyW + 4, kKeyH + 4.5f, 10, kAccent);
        g.roundRect(x, y + 1.5f, kKeyW, kKeyH, 8, kShadow);
        g.roundRectV(x, y + dy, kKeyW, kKeyH, 8, top, bot);
        const bool alt = second_ && k.label2;
        const char* label = alt ? k.label2 : k.label;
        // Second functions show in orange, except on the orange keys themselves.
        const u32 labelInk = (alt && k.kind != Op) ? kOpColor : ink;
        const float cx = x + kKeyW * 0.5f, cy = y + dy + kKeyH * 0.5f;
        if (drawOpSymbol(g, label, cx, cy, labelInk)) continue;
        if (drawPowerLabel(g, label, cx, cy, labelInk)) continue;
        // One size per kind of key: words (sin, ln, Ans) smaller than digits.
        const bool word = strlen(label) > 1 && strcmp(label, "π") != 0;
        const float scale = word ? 0.52f : 0.66f;
        g.text(label, std::round(cx), std::round(cy - g.lineHeight(scale) * 0.5f), scale, labelInk, Align::Center);
    }
}
