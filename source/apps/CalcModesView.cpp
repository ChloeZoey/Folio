#include "apps/CalcModesView.hpp"

#include <3ds.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

#include "core/App.hpp"
#include "core/Date.hpp"
#include "core/Json.hpp"
#include "core/Sound.hpp"
#include "scenes/ActionSheetScene.hpp"
#include "scenes/DatePickerScene.hpp"
#include "ui/Focus.hpp"
#include "ui/Gfx.hpp"
#include "ui/StickPad.hpp"
#include "ui/Theme.hpp"
#include "ui/Widgets.hpp"

using namespace theme;
using calcm::Kind;

namespace {

const u32 kAccentCalc = hex(0x46536A);
const u32 kOpColor = hex(0xF0A030);

struct FieldDef {
    const char* key;     // in calculator.json
    const char* label;
    Kind kind;
    const char* def;     // value on first use and after Reset
};

// Per mode, Standard first (no fields). Years uses Percent's rules (3
// decimals, no sign).
const FieldDef kFields[CalcModesView::kModes][3] = {
    {},
    {{"bill", "Bill", Kind::Money, ""}, {"pct", "Tip", Kind::Percent, "18"}, {"people", "People", Kind::Count, "1"}},
    {{"price", "Price", Kind::Money, ""}, {"off", "Discount", Kind::Percent, "20"}, {"tax", "Tax", Kind::Percent, "0"}},
    {{"x", "X", Kind::Number, ""}, {"y", "Y", Kind::Number, ""}},
    {{"value", "Value", Kind::Number, "1"}},
    {{"days", "Add days", Kind::Number, "30"}},
    {{"amount", "Loan", Kind::Money, ""}, {"rate", "Rate / year", Kind::Percent, "6"}, {"years", "Years", Kind::Percent, "5"}},
};
const int kFieldCount[CalcModesView::kModes] = {0, 3, 3, 2, 1, 1, 3};

const char* const kNames[CalcModesView::kModes] = {"Standard", "Tip", "Discount & tax", "Percent", "Unit converter", "Date", "Loan"};
const char* const kKeys[CalcModesView::kModes] = {"standard", "tip", "discount", "percent", "units", "date", "loan"};

const char* const kTipPresets[] = {"10", "15", "18", "20", "25"};
const char* const kDiscountPresets[] = {"10", "20", "25", "30", "50"};

struct Rect {
    float x, y, w, h;
    bool tapped(const Input& in) const { return in.tappedIn(x, y, w, h); }
    bool held(const Input& in) const { return in.holdingIn(x, y, w, h); }
};

// Left column: fields and pickers. Right: the keypad.
constexpr float kLX = 4, kLW = 152, kFH = 30;
constexpr float kRow0 = 38, kRowStep = 34;

Rect fieldRect(int mode, int i)
{
    switch (mode) {
    case CalcModesView::Tip:
    case CalcModesView::Discount:
        if (i == 2) return {kLX, 134, mode == CalcModesView::Tip ? 88.0f : kLW, kFH};
        return {kLX, kRow0 + i * kRowStep, kLW, kFH};
    case CalcModesView::Units: return {kLX, 70, kLW, kFH};
    case CalcModesView::Date: return {kLX, 136, kLW, kFH};
    default: return {kLX, kRow0 + i * kRowStep, kLW, kFH};
    }
}

// Preset chips under the second field (tip and discount).
Rect presetRect(int i) { return {kLX + i * 31.0f, 106, 28, 24}; }
const Rect kMinus{96, 136, 28, 26}, kPlus{128, 136, 28, 26};   // people
const Rect kRoundRow{kLX, 168, kLW, kFH};
const Rect kSwapXY{kLX, 106, kLW, 26};
const Rect kUnitCat{kLX, 36, kLW, 30}, kUnitFrom{kLX, 104, kLW, 30}, kUnitSwap{kLX, 138, kLW, 24},
           kUnitTo{kLX, 166, kLW, 30}, kUnitResult{kLX, 200, kLW, 30};
const Rect kDateFrom{kLX, 38, kLW, kFH}, kDateTo{kLX, 72, kLW, kFH};
const Rect kTodayFrom{kLX, 106, 74, 24}, kTodayTo{kLX + 78, 106, 74, 24};

struct PadKey { const char* label; int col, row, span; };
const PadKey kPad[] = {
    {"7", 0, 0, 1}, {"8", 1, 0, 1}, {"9", 2, 0, 1}, {"Del", 3, 0, 1},
    {"4", 0, 1, 1}, {"5", 1, 1, 1}, {"6", 2, 1, 1}, {"C", 3, 1, 1},
    {"1", 0, 2, 1}, {"2", 1, 2, 1}, {"3", 2, 2, 1}, {"\u00B1", 3, 2, 1},
    {"0", 0, 3, 2}, {".", 2, 3, 1}, {"Next", 3, 3, 1},
};
constexpr int kPadCount = sizeof(kPad) / sizeof(kPad[0]);
constexpr float kKX = 163, kKY = 38, kKW = 36, kKH = 46, kKGapX = 3, kKGapY = 4;
static_assert(kKX + 4 * kKW + 3 * kKGapX == 316, "keypad reaches the right edge");

Rect padRect(int i)
{
    const PadKey& k = kPad[i];
    return {kKX + k.col * (kKW + kKGapX), kKY + k.row * (kKH + kKGapY), k.span * kKW + (k.span - 1) * kKGapX, kKH};
}

int padKey(const char* label)
{
    for (int i = 0; i < kPadCount; i++)
        if (!strcmp(kPad[i].label, label)) return i;
    return -1;
}

int padDigit(int digit)
{
    const char s[2] = {(char)('0' + digit), 0};
    return padKey(s);
}

// "Wed, December 16, 2026"
std::string longDate(int packed)
{
    const date::Ymd d = date::unpack(packed);
    return std::string(date::weekdayShort(date::weekday(d.y, d.m, d.d))) + ", " + date::formatLong(packed);
}

// "Dec 16, 2026"
std::string shortDate(int packed)
{
    const date::Ymd d = date::unpack(packed);
    char buf[24];
    snprintf(buf, sizeof buf, "%s", date::monthDayYear(d.y, d.m, d.d).c_str());
    return buf;
}

// A tappable row in the style of a field: label left, value right.
// `shortValue` (if any) replaces a value too long to fit.
void drawRow(Gfx& g, const Rect& r, const char* label, const std::string& value, bool held, bool picker, u32 valueInk,
             const std::string& shortValue = "")
{
    focus::add(r.x, r.y, r.w, r.h);
    g.roundRect(r.x, r.y + 1.5f, r.w, r.h, 8, kShadow);
    g.roundRect(r.x, r.y, r.w, r.h, 8, held ? ui(hex(0xDCE6EF)) : ui(hex(0xFFFFFF, 0xF0)));
    const float ls = 0.42f, vs = 0.5f;
    float lw = 0;
    if (label && *label) lw = g.text(label, r.x + 8, r.y + (r.h - g.lineHeight(ls)) * 0.5f, ls, kInkSoft) + 6;
    float right = r.x + r.w - 8;
    if (picker) {   // a small "opens a list" triangle
        const float cx = right - 3, cy = r.y + r.h * 0.5f;
        g.tri(cx - 4, cy - 2, cx + 4, cy - 2, cx, cy + 3, kInkSoft);
        right -= 12;
    }
    const float maxW = right - (r.x + 8 + lw);
    const std::string& shown = !shortValue.empty() && g.textWidth(value.c_str(), vs) > maxW ? shortValue : value;
    g.textFit(shown.c_str(), right, r.y + (r.h - g.lineHeight(vs)) * 0.5f, maxW, vs, valueInk, Align::Right);
}

void drawPanelArea(Gfx& g)
{
    g.setDepth(depth::kPanel);
    drawPanel(g, 14, 24, 372, 184);
    g.setDepth(depth::kContent);
}

// A small labelled figure, centered on cx.
void stat(Gfx& g, float cx, float y, const std::string& label, const std::string& value, u32 ink)
{
    g.textFit(label.c_str(), cx, y, 116, 0.42f, kInkSoft, Align::Center);
    g.textFit(value.c_str(), cx, y + 17, 116, 0.62f, ink, Align::Center);
}

// The answer, big and at the front in 3D.
void hero(Gfx& g, float y, const std::string& label, const std::string& value, u32 ink)
{
    g.setDepth(depth::kContent);
    g.textFit(label.c_str(), 200, y, 340, 0.5f, kInkSoft, Align::Center);
    g.setDepth(depth::kHero);
    float s = 1.35f;
    const float w = g.textWidth(value.c_str(), s);
    if (w > 340) s *= 340 / w;
    g.text(value.c_str(), 200, y + 20 + (1.35f - s) * 15, s, ink, Align::Center);
    g.setDepth(depth::kContent);
}

void separator(Gfx& g, float y) { g.rect(30, y, 340, 1, inkA(0x18)); }

} // namespace

const char* CalcModesView::name(int mode) { return kNames[std::clamp(mode, 0, kModes - 1)]; }
const char* CalcModesView::key(int mode) { return kKeys[std::clamp(mode, 0, kModes - 1)]; }

CalcModesView::CalcModesView()
{
    for (int m = 0; m < kModes; m++)
        for (int i = 0; i < kFieldCount[m]; i++) values_[m][i] = kFields[m][i].def;
    for (int c = 0; c < 8; c++) {
        const calcm::Category& cat = calcm::category(c);
        unitFrom_[c] = cat.defFrom;
        unitTo_[c] = cat.defTo;
    }
}

void CalcModesView::setMode(int mode)
{
    mode_ = std::clamp(mode, 0, kModes - 1);
    chosen_ = true;
    fresh_ = true;
}

int CalcModesView::fieldCount() const { return kFieldCount[mode_]; }
int CalcModesView::dateFrom() const { return dateFrom_ ? dateFrom_ : date::today(); }
int CalcModesView::dateTo() const { return dateTo_ ? dateTo_ : date::today(); }

void CalcModesView::activate(int i)
{
    if (fieldCount() == 0) return;
    active_[mode_] = (i + fieldCount()) % fieldCount();
    fresh_ = true;
}

void CalcModesView::reset()
{
    for (int i = 0; i < fieldCount(); i++) values_[mode_][i] = kFields[mode_][i].def;
    active_[mode_] = 0;
    fresh_ = true;
    if (mode_ == Tip) roundUp_ = false;
    if (mode_ == Units) {
        unitFrom_[unitCat_] = calcm::category(unitCat_).defFrom;
        unitTo_[unitCat_] = calcm::category(unitCat_).defTo;
    }
    if (mode_ == Date) dateFrom_ = dateTo_ = 0;
    touched_ = true;
}

void CalcModesView::typeKey(int k)
{
    if (k < 0 || fieldCount() == 0) return;
    const char* l = kPad[k].label;
    const int a = active_[mode_];
    std::string& t = field(a);
    const Kind kind = kFields[mode_][a].kind;
    bool ok = true;
    if (!strcmp(l, "Next")) {
        activate(a + 1);
    } else if (!strcmp(l, "Del")) {
        ok = !t.empty();
        calcm::backspace(t);
        fresh_ = false;
    } else if (!strcmp(l, "C")) {
        t.clear();
        fresh_ = false;
    } else if (!strcmp(l, "\u00B1")) {
        ok = calcm::toggleSign(t, kind);
        if (ok) fresh_ = false;
    } else {   // a digit or the point; a selected value is replaced
        std::string s = fresh_ ? std::string() : t;
        ok = calcm::typeChar(s, l[0], kind);
        if (ok) { t = s; fresh_ = false; }
    }
    if (ok && strcmp(l, "Next")) touched_ = true;
    sound::play(ok ? Sfx::Tap : Sfx::Error);
}

u32 CalcModesView::stickKeys(const Input& in, int digit)
{
    if (in.pressed(KEY_A)) typeKey(padDigit(digit));
    if (in.pressed(KEY_X)) typeKey(padDigit(0));
    if (in.pressed(KEY_L)) typeKey(padKey("."));
    if (in.repeated(KEY_Y)) typeKey(padKey("Del"));
    if (in.pressed(KEY_R) || in.repeated(KEY_DDOWN)) typeKey(padKey("Next"));
    if (in.repeated(KEY_DUP) && fieldCount() > 0) {
        activate(active_[mode_] - 1);
        sound::play(Sfx::Tap);
    }
    if (in.pressed(KEY_DLEFT)) typeKey(padKey("\u00B1"));
    return KEY_A | KEY_X | KEY_L | KEY_R | KEY_Y | KEY_DUP | KEY_DDOWN | KEY_DLEFT | KEY_DRIGHT;
}

void CalcModesView::openUnitSheet(App& app, int which)
{
    std::vector<std::string> opts;
    int current;
    std::string title;
    if (which == 0) {
        for (int c = 0; c < calcm::categoryCount(); c++) opts.push_back(calcm::category(c).name);
        current = unitCat_;
        title = "Convert";
    } else {
        const calcm::Category& cat = calcm::category(unitCat_);
        for (int u = 0; u < cat.count; u++) opts.push_back(std::string(cat.units[u].name) + " (" + cat.units[u].symbol + ")");
        current = which == 1 ? unitFrom_[unitCat_] : unitTo_[unitCat_];
        title = which == 1 ? "From" : "To";
    }
    sound::play(Sfx::Open);
    const int cat = unitCat_;
    app.push(std::make_unique<ActionSheetScene>(title, opts, current, [this, which, cat](App&, int pick) {
        if (pick < 0) return;
        if (which == 0) unitCat_ = pick;
        else if (which == 1) unitFrom_[cat] = pick;
        else unitTo_[cat] = pick;
        touched_ = true;
    }));
}

void CalcModesView::update(App& app, const Input& in)
{
    touch_ = in;
    for (int i = 0; i < kPadCount; i++) {
        const Rect r = padRect(i);
        if (r.tapped(in)) typeKey(i);
    }
    for (int i = 0; i < fieldCount(); i++) {
        if (fieldRect(mode_, i).tapped(in)) {
            activate(i);
            sound::play(Sfx::Tap);
        }
    }
    // A (with no highlight on a control) goes to the next field; Y deletes.
    if (in.pressed(KEY_A)) typeKey(padKey("Next"));
    if (in.repeated(KEY_Y)) typeKey(padKey("Del"));

    auto preset = [&](const char* value, int fieldIndex) {
        values_[mode_][fieldIndex] = value;
        if (active_[mode_] == fieldIndex) fresh_ = true;
        touched_ = true;
        sound::play(Sfx::Tap);
    };
    switch (mode_) {
    case Tip: {
        for (int i = 0; i < 5; i++)
            if (presetRect(i).tapped(in)) preset(kTipPresets[i], 1);
        const int people = (int)calcm::parse(field(2), 1);
        const int step = kMinus.tapped(in) ? -1 : kPlus.tapped(in) ? 1 : 0;
        if (step) {
            const int n = std::clamp(people + step, 1, 999);
            sound::play(n != people ? Sfx::Tap : Sfx::Error);
            field(2) = std::to_string(n);
            if (active_[mode_] == 2) fresh_ = true;
            touched_ = true;
        }
        if (kRoundRow.tapped(in)) {
            roundUp_ = !roundUp_;
            touched_ = true;
            sound::play(Sfx::Toggle);
        }
        break;
    }
    case Discount:
        for (int i = 0; i < 5; i++)
            if (presetRect(i).tapped(in)) preset(kDiscountPresets[i], 1);
        break;
    case Percent:
        if (kSwapXY.tapped(in)) {
            std::swap(field(0), field(1));
            fresh_ = true;
            touched_ = true;
            sound::play(Sfx::Toggle);
        }
        break;
    case Units:
        if (kUnitCat.tapped(in)) openUnitSheet(app, 0);
        else if (kUnitFrom.tapped(in)) openUnitSheet(app, 1);
        else if (kUnitTo.tapped(in)) openUnitSheet(app, 2);
        else if (kUnitSwap.tapped(in)) {
            std::swap(unitFrom_[unitCat_], unitTo_[unitCat_]);
            touched_ = true;
            sound::play(Sfx::Toggle);
        }
        break;
    case Date: {
        auto pick = [&](const char* title, int initial, int* target) {
            sound::play(Sfx::Open);
            app.push(std::make_unique<DatePickerScene>(title, initial, false, [this, target](App&, int d) {
                if (d > 0) { *target = d; touched_ = true; }
            }));
        };
        if (kDateFrom.tapped(in)) pick("From", dateFrom(), &dateFrom_);
        else if (kDateTo.tapped(in)) pick("To", dateTo(), &dateTo_);
        if (kTodayFrom.tapped(in)) { dateFrom_ = 0; touched_ = true; sound::play(Sfx::Tap); }
        if (kTodayTo.tapped(in)) { dateTo_ = 0; touched_ = true; sound::play(Sfx::Tap); }
        break;
    }
    default: break;
    }
}

// ------------------------------------------------------------------ drawing

void CalcModesView::drawField(Gfx& g, int i)
{
    const Rect r = fieldRect(mode_, i);
    const FieldDef& f = kFields[mode_][i];
    const bool active = active_[mode_] == i;
    focus::add(r.x, r.y, r.w, r.h);
    if (active) g.roundRect(r.x - 2, r.y - 2, r.w + 4, r.h + 4, 10, kAccent);
    else g.roundRect(r.x, r.y + 1.5f, r.w, r.h, 8, kShadow);
    g.roundRect(r.x, r.y, r.w, r.h, 8, ui(hex(0xFFFFFF, 0xF4)));

    const float ls = 0.42f, vs = 0.56f;
    const float lw = g.text(f.label, r.x + 8, r.y + (r.h - g.lineHeight(ls)) * 0.5f, ls, kInkSoft) + 6;
    const std::string& t = field(i);
    const bool empty = t.empty() || t == "-";
    std::string shown = empty ? (f.kind == Kind::Money ? "0.00" : f.kind == Kind::Count ? "1" : "0") : t;
    if (f.kind == Kind::Money) shown = "$" + shown;
    if (f.kind == Kind::Percent && mode_ != Loan) shown += "%";
    if (mode_ == Loan && i == 1) shown += "%";
    if (mode_ == Units) shown += std::string(" ") + calcm::category(unitCat_).units[unitFrom_[unitCat_]].symbol;
    if (mode_ == Date && !empty && t[0] != '-') shown = "+" + shown;

    const float right = r.x + r.w - 8, maxW = right - (r.x + 8 + lw);
    const float y = r.y + (r.h - g.lineHeight(vs)) * 0.5f;
    if (active && fresh_ && !empty) {   // selected: the next digit replaces it
        const float w = std::min(g.textWidth(shown.c_str(), vs), maxW);
        g.roundRect(right - w - 3, r.y + 5, w + 6, r.h - 10, 4, fade(kAccent, 0.28f));
    }
    g.textFit(shown.c_str(), right, y, maxW, vs, empty ? kInkSoft : kInk, Align::Right);
}

void CalcModesView::drawKeypad(Gfx& g, const StickPad& stick)
{
    for (int i = 0; i < kPadCount; i++) {
        const PadKey& k = kPad[i];
        const Rect r = padRect(i);
        focus::add(r.x, r.y, r.w, r.h);
        const bool held = r.held(touch_);
        const float dy = held ? 1.5f : 0;
        u32 top, bot, ink = kInk;
        if (!strcmp(k.label, "Next")) { top = lerp(kAccent, kWhite, 0.2f); bot = kAccentDeep; ink = kWhite; }
        else if (!strcmp(k.label, "Del") || !strcmp(k.label, "C")) { top = ui(hex(0xE9EEF3)); bot = ui(hex(0xD3DCE5)); ink = kDanger; }
        else if (!strcmp(k.label, "\u00B1")) { top = ui(hex(0xE4E9F2)); bot = ui(hex(0xCDD6E3)); ink = g_dark ? hex(0x9FB4D6) : kAccentCalc; }
        else { top = ui(hex(0xFFFFFF, 0xF4)); bot = ui(hex(0xEAF0F5, 0xF4)); }
        if (held) { top = lerp(top, kInk, 0.12f); bot = lerp(bot, kInk, 0.12f); }
        if (stick.on() && i == padDigit(stick.digit()))   // the digit the stick points at
            g.roundRect(r.x - 2, r.y - 2, r.w + 4, r.h + 4.5f, 10, kAccent);
        g.roundRect(r.x, r.y + 1.5f, r.w, r.h, 8, kShadow);
        g.roundRectV(r.x, r.y + dy, r.w, r.h, 8, top, bot);
        const float cx = r.x + r.w * 0.5f, cy = r.y + dy + r.h * 0.5f;
        if (drawCalcKeySymbol(g, k.label, cx, cy, ink)) continue;
        const float scale = strlen(k.label) > 2 ? 0.46f : 0.66f;
        g.text(k.label, std::round(cx), std::round(cy - g.lineHeight(scale) * 0.5f), scale, ink, Align::Center);
    }
}

void CalcModesView::drawBottom(Gfx& g, const StickPad& stick)
{
    for (int i = 0; i < fieldCount(); i++) drawField(g, i);
    const Input& in = touch_;
    switch (mode_) {
    case Tip:
    case Discount: {
        const char* const* presets = mode_ == Tip ? kTipPresets : kDiscountPresets;
        for (int i = 0; i < 5; i++) {
            const Rect r = presetRect(i);
            drawChip(g, r.x, r.y, r.w, r.h, presets[i], field(1) == presets[i], r.held(in), kAccentCalc);
        }
        if (mode_ == Tip) {
            drawChip(g, kMinus.x, kMinus.y, kMinus.w, kMinus.h, "\u2212", false, kMinus.held(in), kAccentCalc);
            drawChip(g, kPlus.x, kPlus.y, kPlus.w, kPlus.h, "+", false, kPlus.held(in), kAccentCalc);
            const Rect& r = kRoundRow;
            drawRow(g, r, "Round up shares", "", r.held(in), false, kInk);
            drawToggle(g, r.x + r.w - 46, r.y + 4, roundUp_, kAccent, false);
        }
        break;
    }
    case Percent:
        drawChip(g, kSwapXY.x, kSwapXY.y, kSwapXY.w, kSwapXY.h, "\u2191\u2193  Swap X and Y", false, kSwapXY.held(in), kAccentCalc);
        g.textWrapped("X% of Y, what percent X is of Y, and the change from X to Y show on top.",
                      kLX + 4, 142, 0.4f, kInkSoft, kLW - 8);
        break;
    case Units: {
        const calcm::Category& cat = calcm::category(unitCat_);
        const calcm::Unit& from = cat.units[unitFrom_[unitCat_]];
        const calcm::Unit& to = cat.units[unitTo_[unitCat_]];
        drawRow(g, kUnitCat, "Convert", cat.name, kUnitCat.held(in), true, kInk);
        drawRow(g, kUnitFrom, "From", from.name, kUnitFrom.held(in), true, kInk, from.symbol);
        drawChip(g, kUnitSwap.x, kUnitSwap.y, kUnitSwap.w, kUnitSwap.h, "\u2191\u2193  Swap", false, kUnitSwap.held(in), kAccentCalc);
        drawRow(g, kUnitTo, "To", to.name, kUnitTo.held(in), true, kInk, to.symbol);
        // The answer, read-only, under the pickers.
        const Rect& r = kUnitResult;
        const double v = calcm::convert(unitCat_, unitFrom_[unitCat_], unitTo_[unitCat_], calcm::parse(field(0)));
        const std::string s = "= " + calcm::sig(v) + " " + to.symbol;
        g.roundRect(r.x, r.y, r.w, r.h, 8, fade(kAccentCalc, 0.12f));
        g.textFit(s.c_str(), r.x + r.w - 8, r.y + (r.h - g.lineHeight(0.56f)) * 0.5f, r.w - 16, 0.56f, kInk, Align::Right);
        break;
    }
    case Date:
        drawRow(g, kDateFrom, "From", shortDate(dateFrom()), kDateFrom.held(in), false, kInk);
        drawRow(g, kDateTo, "To", shortDate(dateTo()), kDateTo.held(in), false, kInk);
        drawChip(g, kTodayFrom.x, kTodayFrom.y, kTodayFrom.w, kTodayFrom.h, "From today", dateFrom_ == 0, kTodayFrom.held(in), kAccentCalc);
        drawChip(g, kTodayTo.x, kTodayTo.y, kTodayTo.w, kTodayTo.h, "To today", dateTo_ == 0, kTodayTo.held(in), kAccentCalc);
        g.textWrapped("\u00B1 makes the days negative: count back from the From date.",
                      kLX + 4, 172, 0.4f, kInkSoft, kLW - 8);
        break;
    default: break;
    }
    drawKeypad(g, stick);
}

void CalcModesView::drawPrompts(Gfx& g, bool stickOn)
{
    struct P { const char* button; const char* label; };
    static const P kStick[] = {{"\uE077", "Point"}, {"\uE000", "Type"}, {"\uE002", "0"}, {"\uE004", "."}, {"\uE003", "Delete"},
                               {"\uE005", "Next"}, {"\uE006", "Field, \u00B1"}, {"\uE001", "Done"}};
    static const P kButtons[] = {{"\uE004\uE005", "Mode"}, {"\uE000", "Next field"}, {"\uE003", "Delete"}, {"SELECT", "Circle Pad typing"}};
    const P* ps = stickOn ? kStick : kButtons;
    const int n = stickOn ? 8 : 4;
    float scale = 0.44f, gap = 14;
    auto total = [&]() {
        float w = 0;
        for (int i = 0; i < n; i++) w += promptWidth(g, ps[i].button, ps[i].label, scale);
        return w + gap * (n - 1);
    };
    while (total() > 380 && scale > 0.34f) { gap = std::max(6.0f, gap - 2); if (gap <= 6) scale -= 0.02f; }
    float x = std::round(200 - total() * 0.5f);
    for (int i = 0; i < n; i++) x += drawPrompt(g, x, 215, ps[i].button, ps[i].label, stickOn ? kAccentDeep : kInkSoft, scale) + gap;
}

void CalcModesView::drawTop(Gfx& g, bool stickOn)
{
    drawPanelArea(g);
    const std::string dash = "\u2013";
    switch (mode_) {
    case Tip: {
        const long long bill = calcm::parseCents(field(0));
        const double pct = calcm::parse(field(1));
        const int people = std::max(1, (int)calcm::parse(field(2), 1));
        const calcm::Tip t = calcm::tip(bill, pct, people, roundUp_);
        stat(g, 80, 34, "Bill", calcm::money(bill), kInk);
        stat(g, 200, 34, "Tip " + calcm::percent(roundUp_ ? t.effectivePct : pct, roundUp_ ? 1 : 3), calcm::money(t.tip), kInk);
        stat(g, 320, 34, "Total", calcm::money(t.total), kInk);
        separator(g, 80);
        hero(g, 92, people > 1 ? "Each of " + std::to_string(people) + " people pays" : "Total to pay", calcm::money(t.each), kInk);
        std::string note;
        if (roundUp_) {
            const calcm::Tip exact = calcm::tip(bill, pct, people, false);
            if (exact.each != t.each) note = "Rounded up from " + calcm::money(exact.each) + (people > 1 ? " each" : "");
        } else if (people > 1 && t.each * people != t.total) {
            note = "Shares rounded up to the cent: " + calcm::money(t.each * people - t.total) + " extra in all";
        }
        if (!note.empty()) g.textFit(note.c_str(), 200, 176, 340, 0.44f, kInkSoft, Align::Center);
        break;
    }
    case Discount: {
        const long long price = calcm::parseCents(field(0));
        const double off = calcm::parse(field(1)), tax = calcm::parse(field(2));
        const calcm::Discount d = calcm::discount(price, off, tax);
        stat(g, 80, 34, "You save", calcm::money(d.savings), kGood);
        stat(g, 200, 34, "Before tax", calcm::money(d.afterDiscount), kInk);
        stat(g, 320, 34, "Tax " + calcm::percent(tax, 3), calcm::money(d.tax), kInk);
        separator(g, 80);
        hero(g, 92, "Final price", calcm::money(d.finalPrice), kInk);
        const std::string note = calcm::money(price) + " less " + calcm::percent(std::clamp(off, 0.0, 100.0), 3) +
                                 (d.tax ? " plus " + calcm::percent(tax, 3) + " tax" : "");
        g.textFit(note.c_str(), 200, 176, 340, 0.44f, kInkSoft, Align::Center);
        break;
    }
    case Percent: {
        const bool hasX = !field(0).empty() && field(0) != "-", hasY = !field(1).empty() && field(1) != "-";
        const double x = calcm::parse(field(0)), y = calcm::parse(field(1));
        const std::string xs = hasX ? calcm::number(x, 6) : "X", ys = hasY ? calcm::number(y, 6) : "Y";
        double out = 0;
        struct Row { std::string label, value; };
        const Row rows[3] = {
            {xs + "% of " + ys, hasX && hasY ? calcm::sig(calcm::percentOf(x, y), 10) : dash},
            {xs + " is what percent of " + ys, hasX && hasY && calcm::whatPercent(x, y, out) ? calcm::percent(out) : dash},
            {"Change from " + xs + " to " + ys, hasX && hasY && calcm::percentChange(x, y, out) ? calcm::signedPercent(out) : dash},
        };
        for (int i = 0; i < 3; i++) {
            const float ry = 30 + i * 58;
            if (i) separator(g, ry - 4);
            g.textFit(rows[i].label.c_str(), 30, ry + 2, 340, 0.46f, kInkSoft);
            g.setDepth(depth::kHero);
            g.textFit(rows[i].value.c_str(), 370, ry + 18, 340, 0.92f, kInk, Align::Right);
            g.setDepth(depth::kContent);
        }
        break;
    }
    case Units: {
        const calcm::Category& cat = calcm::category(unitCat_);
        const int from = unitFrom_[unitCat_], to = unitTo_[unitCat_];
        const double v = calcm::parse(field(0));
        const std::string lead = calcm::sig(v) + " " + cat.units[from].symbol + " =";
        g.setDepth(depth::kContent);
        g.textFit(lead.c_str(), 200, 30, 340, 0.5f, kInkSoft, Align::Center);
        hero(g, 30, "", calcm::sig(calcm::convert(unitCat_, from, to, v)) + " " + cat.units[to].symbol, kInk);
        g.textFit(cat.units[to].name, 200, 96, 340, 0.42f, kInkSoft, Align::Center);
        separator(g, 116);
        // The same value in the category's other units.
        int cell = 0;
        for (int u = 0; u < cat.count && cell < 9; u++) {
            if (u == from) continue;
            const float cx = 30 + (cell % 3) * 116, cy = 124 + (cell / 3) * 26;
            const std::string s = calcm::sig(calcm::convert(unitCat_, from, u, v)) + " " + cat.units[u].symbol;
            g.textFit(s.c_str(), cx, cy, 110, 0.48f, u == to ? kAccentDeep : kInk);
            cell++;
        }
        break;
    }
    case Date: {
        const int a = dateFrom(), b = dateTo();
        const long n = date::diffDays(a, b);
        const long days = (long)std::clamp(calcm::parse(field(0)), -365000.0, 365000.0);   // a thousand years
        hero(g, 30, n < 0 ? "Days between (To is before From)" : "Days between", std::to_string(n < 0 ? -n : n) + (n == 1 || n == -1 ? " day" : " days"), kInk);
        std::string sub;
        if (n >= 7 || n <= -7) sub = calcm::weeksDays(n);
        if (n >= 28 || n <= -28) sub += "  \u00B7  " + calcm::calendarSpanText(a, b);
        if (!sub.empty()) g.textFit(sub.c_str(), 200, 94, 340, 0.44f, kInkSoft, Align::Center);
        separator(g, 116);
        auto line = [&](float y, const std::string& label, const std::string& value, u32 ink) {
            g.textFit(label.c_str(), 30, y, 110, 0.46f, kInkSoft);
            g.textFit(value.c_str(), 370, y, 220, 0.52f, ink, Align::Right);
        };
        line(124, "From", longDate(a), kInk);
        line(148, "To", longDate(b), kInk);
        const std::string plus = std::string("From ") + (days < 0 ? "\u2212 " : "+ ") + std::to_string(days < 0 ? -days : days) + (days == 1 || days == -1 ? " day" : " days");
        line(176, plus, longDate(date::addDays(a, (int)days)), kAccentDeep);
        break;
    }
    case Loan: {
        const long long amount = calcm::parseCents(field(0));
        const double rate = calcm::parse(field(1)), years = calcm::parse(field(2));
        const calcm::Loan l = calcm::loan(amount, rate, years);
        hero(g, 30, "Monthly payment", l.ok ? calcm::money(l.payment) : dash, kInk);
        separator(g, 100);
        if (l.ok) {
            stat(g, 80, 110, "Total paid", calcm::money(l.total), kInk);
            stat(g, 200, 110, "Interest", calcm::money(l.interest), l.interest > 0 ? kDanger : kInk);
            stat(g, 320, 110, "Payments", std::to_string(l.months), kInk);
            const std::string note = calcm::money(amount) + " over " + calcm::number(years, 3) + (years == 1 ? " year" : " years") +
                                     " at " + calcm::percent(rate, 3) + " a year";
            g.textFit(note.c_str(), 200, 170, 340, 0.44f, kInkSoft, Align::Center);
        } else {
            g.text("Enter the loan amount, rate and years", 200, 130, 0.46f, kInkSoft, Align::Center);
        }
        break;
    }
    default: break;
    }
    drawPrompts(g, stickOn);
}

// ------------------------------------------------------------------ saving

void CalcModesView::load(json_t* m, bool mayChangeMode)
{
    if (!json_is_object(m)) return;
    if (!chosen_ && mayChangeMode) mode_ = std::clamp((int)json::integer(m, "mode", Standard), 0, kModes - 1);
    if (touched_) return;
    for (int mode = 1; mode < kModes; mode++) {
        json_t* o = json_object_get(m, kKeys[mode]);
        if (!json_is_object(o)) continue;
        for (int i = 0; i < kFieldCount[mode]; i++) {
            json_t* s = json_object_get(o, kFields[mode][i].key);
            if (json_is_string(s)) values_[mode][i] = std::string(json_string_value(s)).substr(0, 14);
        }
    }
    roundUp_ = json::boolean(m, "roundUp", roundUp_);
    unitCat_ = std::clamp((int)json::integer(m, "unitCat", 0), 0, calcm::categoryCount() - 1);
    json_t* from = json_object_get(m, "unitFrom");
    json_t* to = json_object_get(m, "unitTo");
    for (int c = 0; c < calcm::categoryCount(); c++) {
        const int n = calcm::category(c).count;
        if (json_t* v = json_array_get(from, c); json_is_integer(v)) unitFrom_[c] = std::clamp((int)json_integer_value(v), 0, n - 1);
        if (json_t* v = json_array_get(to, c); json_is_integer(v)) unitTo_[c] = std::clamp((int)json_integer_value(v), 0, n - 1);
    }
    dateFrom_ = (int)json::integer(m, "dateFrom", 0);
    dateTo_ = (int)json::integer(m, "dateTo", 0);
}

json_t* CalcModesView::save() const
{
    json_t* m = json_object();
    json::set(m, "mode", mode_);
    for (int mode = 1; mode < kModes; mode++) {
        json_t* o = json_object();
        for (int i = 0; i < kFieldCount[mode]; i++) json::set(o, kFields[mode][i].key, values_[mode][i]);
        json_object_set_new(m, kKeys[mode], o);
    }
    json::set(m, "roundUp", roundUp_);
    json::set(m, "unitCat", unitCat_);
    json_t* from = json_array();
    json_t* to = json_array();
    for (int c = 0; c < calcm::categoryCount(); c++) {
        json_array_append_new(from, json_integer(unitFrom_[c]));
        json_array_append_new(to, json_integer(unitTo_[c]));
    }
    json_object_set_new(m, "unitFrom", from);
    json_object_set_new(m, "unitTo", to);
    json::set(m, "dateFrom", dateFrom_);
    json::set(m, "dateTo", dateTo_);
    return m;
}
