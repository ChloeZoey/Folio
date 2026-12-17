#include "apps/CalculatorScene.hpp"

#include <3ds.h>
#include <algorithm>
#include <cstring>

#include "apps/CalcEngine.hpp"
#include "core/App.hpp"
#include "core/DebugOpen.hpp"
#include "core/Json.hpp"
#include "core/Sound.hpp"
#include "core/Storage.hpp"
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
constexpr float kPadX = 4, kPadY = 36, kGap = 3;   // back button above the keys
constexpr float kKeyW = (320 - 2 * kPadX - (kCols - 1) * kGap) / kCols;
constexpr float kKeyH = (240 - kPadY - 4 - (kRows - 1) * kGap) / kRows;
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

// Crisp + - × ÷ = symbols for the operator keys (the font's are tiny).
bool drawOpSymbol(Gfx& g, const char* label, float cx, float cy, u32 color)
{
    const float r = 7, t = 2.6f;
    if (!strcmp(label, "+")) {
        g.rect(cx - r, cy - t / 2, 2 * r, t, color);
        g.rect(cx - t / 2, cy - r, t, 2 * r, color);
    } else if (!strcmp(label, "-")) {
        g.rect(cx - r, cy - t / 2, 2 * r, t, color);
    } else if (!strcmp(label, "×")) {
        g.line(cx - r * 0.75f, cy - r * 0.75f, cx + r * 0.75f, cy + r * 0.75f, t, color);
        g.line(cx - r * 0.75f, cy + r * 0.75f, cx + r * 0.75f, cy - r * 0.75f, t, color);
    } else if (!strcmp(label, "÷")) {
        g.rect(cx - r, cy - t / 2, 2 * r, t, color);
        g.circle(cx, cy - 5, 1.8f, color);
        g.circle(cx, cy + 5, 1.8f, color);
    } else if (!strcmp(label, "=")) {
        g.rect(cx - r, cy - 4, 2 * r, t, color);
        g.rect(cx - r, cy + 2, 2 * r, t, color);
    } else {
        return false;
    }
    return true;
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

CalculatorScene::CalculatorScene()
{
    tapeList_.setBounds(24, 26, 352, 122);
    tapeList_.setRowHeight(40);
    tapeList_.setDpadOnly(true);   // the D-pad is the keypad highlight; the Circle Pad scrolls the tape
    load();
    if (debugDemo()) {
        for (const char* t : {"2", "×", "(", "3", "+", "4", ")", "-", "sqrt(", "9", ")"}) tokens_.push_back(t);
        evaluateNow();
        for (const char* t : {"sin(", "3", "0", ")", "+", "π", "^2", "÷", "4"}) tokens_.push_back(t);
    }
}

CalculatorScene::~CalculatorScene() { save(); }

void CalculatorScene::load()
{
    json::Ref root = json::load(storage::path(kFile));
    if (!root) return;
    degrees_ = json::boolean(root.get(), "degrees", true);
    ans_ = json::real(root.get(), "ans", 0);
    size_t i;
    json_t* v;
    json_array_foreach(json_object_get(root.get(), "tape"), i, v) {
        tape_.push_back({json::str(v, "expr"), json::str(v, "result"), json::real(v, "value")});
    }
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

void CalculatorScene::update(App& app, const Input& in, float dt)
{
    const bool backTap = back_.update(in);
    second_ = (in.held & KEY_L) != 0;
    tapeList_.update(in, dt, ListView::kDpad, false);
    tapeList_.scrollBy(TopScroll::stickSpeed() * dt);

    held_ = -1;
    for (int i = 0; i < kRows * kCols; i++) {
        float x, y;
        keyRect(i, x, y);
        if (in.holdingIn(x, y, kKeyW, kKeyH)) held_ = i;
        if (in.tappedIn(x, y, kKeyW, kKeyH)) press(i, second_);
    }

    if (in.pressed(KEY_A)) evaluateNow();
    if (in.pressed(KEY_R)) {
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

void CalculatorScene::drawTop(Gfx& g)
{
    // Tape
    g.setDepth(depth::kPanel);
    drawPanel(g, 14, 24, 372, 128);
    g.setDepth(depth::kContent);
    if (tape_.empty()) {
        g.text("Your calculations print here", 200, 78, 0.5f, kInkSoft, Align::Center);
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
        g.roundRect(x, y + 1.5f, kKeyW, kKeyH, 8, kShadow);
        g.roundRectV(x, y + dy, kKeyW, kKeyH, 8, top, bot);
        const char* label = (second_ && k.label2) ? k.label2 : k.label;
        if (drawOpSymbol(g, label, x + kKeyW * 0.5f, y + dy + kKeyH * 0.5f, ink)) continue;
        const float scale = strlen(label) > 2 ? 0.5f : 0.66f;
        g.text(label, x + kKeyW * 0.5f, y + dy + (kKeyH - g.lineHeight(scale)) * 0.5f, scale,
               (second_ && k.label2) ? kOpColor : ink, Align::Center);
    }
}
