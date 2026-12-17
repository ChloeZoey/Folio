#include "apps/AmountPad.hpp"

#include <3ds.h>
#include <algorithm>
#include <cstring>

#include "core/App.hpp"
#include "core/Input.hpp"
#include "core/Sound.hpp"
#include "ui/Focus.hpp"
#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"

using namespace theme;

namespace {
const char* const kKeys[12] = {"7", "8", "9", "4", "5", "6", "1", "2", "3", ".", "0", "Del"};   // as in the Calculator
constexpr int kDel = 11;

int keyOf(char c)
{
    for (int i = 0; i < 12; i++) if (kKeys[i][0] == c && kKeys[i][1] == 0) return i;
    return -1;
}
} // namespace

// ================================================================ AmountPad

void AmountPad::setLayout(float x, float y, float keyW, float keyH, float gap)
{
    x_ = x; y_ = y; keyW_ = keyW; keyH_ = keyH; gap_ = gap;
}

void AmountPad::setStickChip(float x, float y, float w, float h)
{
    sx_ = x; sy_ = y; sw_ = w; sh_ = h;
}

void AmountPad::keyRect(int i, float& x, float& y) const
{
    x = x_ + (i % 3) * (keyW_ + gap_);
    y = y_ + (i / 3) * (keyH_ + gap_);
}

void AmountPad::press(int key)
{
    if (key < 0) return;
    const bool ok = key == kDel ? value_.backspace() : value_.press(kKeys[key][0]);
    sound::play(ok ? Sfx::Tap : Sfx::Error);
}

bool AmountPad::updateStick(App& app, Input& in)
{
    stickHeld_ = sw_ > 0 && in.holdingIn(sx_, sy_, sw_, sh_);
    if (in.pressed(KEY_SELECT) || (sw_ > 0 && in.tappedIn(sx_, sy_, sw_, sh_))) {
        stick_.toggle();
        sound::play(Sfx::Toggle);
        app.toast(stick_.on() ? "\uE077 typing: point at a digit, press \uE000" : "\uE077 typing off");
    }
    if (!stick_.on()) return false;
    const int digit = stick_.update();
    StickPad::mask(in);
    if (in.pressed(KEY_A)) press(keyOf((char)('0' + digit)));
    if (in.pressed(KEY_X)) press(keyOf('0'));
    if (in.pressed(KEY_L)) press(keyOf('.'));
    if (in.repeated(KEY_Y)) press(kDel);
    const bool finish = in.pressed(KEY_R);
    if (in.pressed(KEY_B)) {
        stick_.setOn(false);
        sound::play(Sfx::Toggle);
    }
    const u32 used = KEY_A | KEY_X | KEY_Y | KEY_L | KEY_R | KEY_B;
    in.down &= ~used;
    in.held &= ~used;
    in.repeat &= ~used;
    return finish;
}

void AmountPad::update(const Input& in)
{
    held_ = -1;
    for (int i = 0; i < 12; i++) {
        float x, y;
        keyRect(i, x, y);
        if (in.holdingIn(x, y, keyW_, keyH_)) held_ = i;
        if (in.tappedIn(x, y, keyW_, keyH_)) press(i);
    }
    if (in.repeated(KEY_Y)) press(kDel);
}

void AmountPad::draw(Gfx& g, u32 accent) const
{
    for (int i = 0; i < 12; i++) {
        float x, y;
        keyRect(i, x, y);
        focus::add(x, y, keyW_, keyH_);
        const bool held = held_ == i;
        if (stick_.on() && kKeys[i][0] == '0' + stick_.digit() && kKeys[i][1] == 0)   // the digit the stick points at
            g.roundRect(x - 2, y - 2, keyW_ + 4, keyH_ + 4.5f, 10, accent);
        g.roundRect(x, y + 1.5f, keyW_, keyH_, 8, kShadow);
        const float dy = held ? 1.5f : 0;
        g.roundRectV(x, y + dy, keyW_, keyH_, 8,
                     held ? ui(hex(0xDCE6EF)) : ui(hex(0xFFFFFF, 0xF4)), held ? ui(hex(0xCAD7E3)) : ui(hex(0xEAF0F5, 0xF4)));
        const float scale = i == kDel ? 0.5f : 0.66f;
        g.text(kKeys[i], x + keyW_ * 0.5f, y + dy + (keyH_ - g.lineHeight(scale)) * 0.5f, scale,
               i == kDel ? kDanger : kInk, Align::Center);
    }
    if (sw_ > 0) drawChip(g, sx_, sy_, sw_, sh_, "Stick", stick_.on(), stickHeld_, accent);
}

void AmountPad::drawStickHelp(Gfx& g, float x, float y, const char* finish) const
{
    const float c2 = x + 84;
    drawPrompt(g, x, y, "\uE077", "Point", kInk, 0.42f);
    drawPrompt(g, c2, y, "\uE000", "Type", kInk, 0.42f);
    drawPrompt(g, x, y + 17, "\uE002", "0", kInk, 0.42f);
    drawPrompt(g, c2, y + 17, "\uE004", ".", kInk, 0.42f);
    drawPrompt(g, x, y + 34, "\uE003", "Delete", kInk, 0.42f);
    drawPrompt(g, c2, y + 34, "\uE005", finish, kInk, 0.42f);
    drawPrompt(g, x, y + 51, "\uE001", "Stick off", kInk, 0.42f);
}

// ========================================================= AmountEntryScene

namespace {
constexpr float kPadY = 112, kKeyW = 64, kKeyH = 28, kGap = 3;
constexpr float kSideX = 212, kSideW = 102;
constexpr float kSaveY = kPadY, kSaveH = 2 * kKeyH + kGap;
constexpr float kNoneY = kPadY + 2 * (kKeyH + kGap), kNoneH = kKeyH;
constexpr float kStickY = kPadY + 3 * (kKeyH + kGap), kStickH = kKeyH;
}

AmountEntryScene::AmountEntryScene(std::string title, std::string blurb, long long cents, std::string symbol,
                                   bool allowNone, u32 accent, Callback onClose)
    : title_(std::move(title)), blurb_(std::move(blurb)), symbol_(std::move(symbol)), allowNone_(allowNone),
      accent_(accent), onClose_(std::move(onClose))
{
    pad_.setLayout(8, kPadY, kKeyW, kKeyH, kGap);
    pad_.setStickChip(kSideX, kStickY, kSideW, kStickH);
    pad_.value().setCents(cents);
}

void AmountEntryScene::finish(App& app, bool saved, long long cents)
{
    if (closed_) return;
    closed_ = true;
    sound::play(saved ? Sfx::Success : Sfx::Close);
    if (onClose_) onClose_(app, saved, cents);
    app.pop();
}

void AmountEntryScene::update(App& app, const Input& input, float)
{
    if (closed_) return;
    Input in = input;
    if (pad_.updateStick(app, in)) { finish(app, true, pad_.value().cents()); return; }
    const bool backTap = back_.update(in);
    pad_.update(in);
    held_ = -1;
    if (in.holdingIn(kSideX, kSaveY, kSideW, kSaveH)) held_ = 0;
    if (allowNone_ && in.holdingIn(kSideX, kNoneY, kSideW, kNoneH)) held_ = 1;
    if (in.pressed(KEY_A) || in.tappedIn(kSideX, kSaveY, kSideW, kSaveH)) {
        finish(app, true, pad_.value().cents());
    } else if (allowNone_ && in.tappedIn(kSideX, kNoneY, kSideW, kNoneH)) {
        finish(app, true, 0);
    } else if (in.pressed(KEY_B) || backTap) {
        finish(app, false, 0);
    }
}

void AmountEntryScene::drawTop(Gfx& g)
{
    g.setDepth(depth::kPanel);
    drawPanel(g, 14, 28, 372, 204);
    g.setDepth(depth::kContent);
    g.text(title_.c_str(), 200, 38, 0.55f, kInkSoft, Align::Center);
    const std::string amount = pad_.value().display(symbol_);
    const float w = g.textWidth(amount.c_str(), 1.6f);
    const float scale = std::min(1.6f, 1.6f * 340 / std::max(1.0f, w));
    g.setDepth(depth::kHero);
    g.text(amount.c_str(), 200, 112 - g.lineHeight(scale) * 0.5f, scale,
           pad_.value().cents() ? kInk : kInkSoft, Align::Center);
    g.setDepth(depth::kContent);
    if (pad_.stickOn()) {
        pad_.drawStickHelp(g, 130, 160, "Save");
    } else {
        g.textWrapped(blurb_.c_str(), 40, 152, 0.42f, kInkSoft, 320);
        float x = 200 - (promptWidth(g, "\uE000", "Save", 0.42f) + promptWidth(g, "\uE001", "Cancel", 0.42f) +
                         promptWidth(g, "\uE003", "Delete", 0.42f) + promptWidth(g, "SELECT", "Stick", 0.42f) + 42) * 0.5f;
        x += drawPrompt(g, x, 208, "\uE000", "Save", kInkSoft, 0.42f) + 14;
        x += drawPrompt(g, x, 208, "\uE001", "Cancel", kInkSoft, 0.42f) + 14;
        x += drawPrompt(g, x, 208, "\uE003", "Delete", kInkSoft, 0.42f) + 14;
        drawPrompt(g, x, 208, "SELECT", "Stick", kInkSoft, 0.42f);
    }
}

void AmountEntryScene::drawBottom(Gfx& g)
{
    back_.draw(g);
    g.textFit(title_.c_str(), kBackRight + 8, 12, 314 - kBackRight - 8, 0.5f, kInkSoft);
    const std::string amount = pad_.value().display(symbol_);
    g.roundRect(8, 44, 304, 52, 12, ui(hex(0xFFFFFF, 0xE8)));
    g.textFit(amount.c_str(), 300, 44 + (52 - g.lineHeight(0.9f)) * 0.5f, 284, 0.9f,
              pad_.value().cents() ? kInk : kInkSoft, Align::Right);
    pad_.draw(g, accent_);
    drawButton(g, kSideX, kSaveY, kSideW, kSaveH, "Save", held_ == 0, accent_);
    if (allowNone_) drawChip(g, kSideX, kNoneY, kSideW, kNoneH, "None", false, held_ == 1, accent_);
}
