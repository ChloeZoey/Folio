#include "scenes/LockScene.hpp"

#include <3ds.h>
#include <cmath>
#include <cstdio>

#include "core/App.hpp"
#include "core/Clock.hpp"
#include "core/Date.hpp"
#include "core/Input.hpp"
#include "core/Sound.hpp"
#include "ui/BigClock.hpp"
#include "ui/Focus.hpp"
#include "ui/Gfx.hpp"
#include "ui/Icons.hpp"
#include "ui/Theme.hpp"
#include "ui/Widgets.hpp"

using namespace theme;

namespace {
constexpr int kMinPin = 4, kMaxPin = 8, kMinDots = 4;
// PIN pad
constexpr float kKeyW = 86, kKeyH = 36, kKeyGap = 6, kPadX = (320 - 3 * kKeyW - 2 * kKeyGap) / 2, kPadY = 62;
const char* const kKeys[12] = {"7", "8", "9", "4", "5", "6", "1", "2", "3", "Del", "0", "OK"};   // same layout as the Calculator
// Pattern grid
constexpr float kDotGap = 62, kGridCX = 160, kGridCY = 128, kHitR = 24;

float dotX(int d) { return kGridCX + (d % 3 - 1) * kDotGap; }
float dotY(int d) { return kGridCY + (d / 3 - 1) * kDotGap; }
} // namespace

LockScene::LockScene(Mode mode, lock::Type type, std::string purpose, Callback onDone)
    : mode_(mode), type_(type == lock::None ? lock::Pin : type), purpose_(std::move(purpose)), onDone_(std::move(onDone))
{
    if (mode_ == Unlock) lock::setShowing(true);
}

LockScene::~LockScene()
{
    if (mode_ == Unlock) lock::setShowing(false);
}

const char* LockScene::prompt() const
{
    const bool pin = type_ == lock::Pin;
    if (mode_ == Setup) {
        if (first_.empty()) return pin ? "Choose a PIN" : "Draw a new pattern";
        return pin ? "Enter the PIN again" : "Draw the pattern again";
    }
    return pin ? "Enter your PIN" : "Draw your pattern";
}

void LockScene::finish(App& app, bool ok, const std::string& secret)
{
    if (done_) return;
    done_ = true;
    app.pop();
    if (onDone_) onDone_(app, ok, secret);
}

void LockScene::fail(const char* message)
{
    message_ = message;
    shake_ = 0.4f;
    entry_.clear();
    dots_.clear();
    sound::play(Sfx::Error);
}

std::string LockScene::patternString() const
{
    std::string s;
    for (size_t i = 0; i < dots_.size(); i++) s += (i ? "-" : "") + std::to_string(dots_[i]);
    return s;
}

void LockScene::submit(App&)
{
    const std::string secret = type_ == lock::Pin ? entry_ : patternString();
    if (type_ == lock::Pin && (int)entry_.size() < kMinPin) { fail("Use at least 4 digits"); return; }
    if (type_ == lock::Pattern && (int)dots_.size() < kMinDots) { fail("Connect at least 4 dots"); return; }

    if (mode_ == Setup) {
        if (first_.empty()) {
            first_ = secret;
            entry_.clear();
            dots_.clear();
            message_.clear();
            sound::play(Sfx::Tap);
        } else if (secret != first_) {
            first_.clear();
            fail("Those didn't match. Start over.");
        } else {
            checking_ = 2;   // finish next frames (shows "Saving...")
        }
        return;
    }
    checking_ = 2;   // run the slow check after a "Checking..." frame is drawn
}

void LockScene::addDot(int d)
{
    for (int x : dots_) if (x == d) return;
    // Passing straight over a middle dot picks it up too (0 -> 2 adds 1).
    if (!dots_.empty()) {
        int a = dots_.back();
        int ax = a % 3, ay = a / 3, bx = d % 3, by = d / 3;
        if ((ax + bx) % 2 == 0 && (ay + by) % 2 == 0) {
            int mid = (ay + by) / 2 * 3 + (ax + bx) / 2;
            bool used = false;
            for (int x : dots_) used |= x == mid;
            if (!used && mid != d) dots_.push_back(mid);
        }
    }
    dots_.push_back(d);
    sound::play(Sfx::Tap);
}

void LockScene::updatePin(App& app, const Input& in)
{
    heldKey_ = -1;
    for (int k = 0; k < 12; k++) {
        const float x = kPadX + (k % 3) * (kKeyW + kKeyGap), y = kPadY + (k / 3) * (kKeyH + kKeyGap);
        if (in.holdingIn(x, y, kKeyW, kKeyH)) heldKey_ = k;
        if (!in.tappedIn(x, y, kKeyW, kKeyH)) continue;
        if (k == 9) { if (!entry_.empty()) entry_.pop_back(); sound::play(Sfx::Tap); }
        else if (k == 11) submit(app);
        else if ((int)entry_.size() < kMaxPin) { entry_ += kKeys[k]; message_.clear(); sound::play(Sfx::Tap); }
    }
    if (in.pressed(KEY_A)) submit(app);
    if (in.repeated(KEY_B) && !entry_.empty()) entry_.pop_back();
}

void LockScene::updatePattern(App& app, const Input& in)
{
    if (in.touchDown) { dots_.clear(); tracing_ = true; message_.clear(); }
    if (tracing_ && in.touching) {
        fingerX_ = in.x;
        fingerY_ = in.y;
        for (int d = 0; d < 9; d++) {
            const float dx = in.x - dotX(d), dy = in.y - dotY(d);
            if (dx * dx + dy * dy < kHitR * kHitR) addDot(d);
        }
    }
    if (tracing_ && in.touchUp) {
        tracing_ = false;
        if (!dots_.empty()) submit(app);
    }
}

void LockScene::update(App& app, const Input& in, float dt)
{
    if (shake_ > 0) shake_ -= dt;

    if (checking_ > 0 && --checking_ == 0) {
        const std::string secret = type_ == lock::Pin ? entry_ : patternString();
        if (mode_ == Setup) { finish(app, true, secret); return; }
        bool right = false;
        app.runBusy(mode_ == Unlock ? "Unlocking" : "Checking",
                    [&](const Progress& p) { right = lock::verify(secret, p); });
        if (right) {
            lock::noteSuccess();
            sound::play(Sfx::Success);
            finish(app, true, secret);
        } else {
            lock::noteFailure();
            fail(type_ == lock::Pin ? "Wrong PIN" : "Wrong pattern");
        }
        return;
    }
    if (checking_ > 0) return;

    if (mode_ != Unlock && (in.pressed(KEY_SELECT) || (in.pressed(KEY_B) && entry_.empty() && dots_.empty()))) {
        sound::play(Sfx::Close);
        finish(app, false, "");
        return;
    }
    if (mode_ != Setup && lock::secondsLocked() > 0) return;

    if (type_ == lock::Pin) updatePin(app, in);
    else updatePattern(app, in);
}

void LockScene::drawTop(Gfx& g)
{
    const LocalTime now = rtc::now();
    g.setDepth(depth::kHero);
    BigClockStyle style;
    style.size = 0.9f;
    style.on = kInk;
    style.off = inkA(0x10);
    style.accent = kAccentDeep;
    style.showSeconds = false;
    drawBigClock(g, 200, 34, now, style);

    g.setDepth(depth::kContent);
    char dateBuf[48];
    rtc::formatLongDate(dateBuf, sizeof dateBuf, now);
    g.text(dateBuf, 200, 108, 0.55f, kInkSoft, Align::Center);

    g.setDepth(depth::kPanel);
    drawPanel(g, 70, 140, 260, 84);
    g.setDepth(depth::kContent);
    drawIcon(g, IconId::Lock, 104, 182, 34, kAccentDeep, ui(hex(0xF8FAFC)));   // keyhole in the panel colour
    const char* head = mode_ == Unlock ? "PocketOS is locked" : (purpose_.empty() ? "Confirm it's you" : purpose_.c_str());
    g.textFit(head, 132, 154, 190, 0.55f, kInk);

    std::string line = prompt();
    u32 color = kInkSoft;
    if (checking_ > 0) line = mode_ == Setup ? "Saving..." : "Checking...";
    else if (mode_ != Setup && lock::secondsLocked() > 0) {
        char buf[48];
        snprintf(buf, sizeof buf, "Too many tries. Wait %d s", lock::secondsLocked());
        line = buf;
        color = kDanger;
    } else if (!message_.empty()) {
        line = message_;
        color = kDanger;
    }
    g.textFit(line.c_str(), 132, 178, 190, 0.48f, color);
    if (mode_ != Unlock) drawPrompt(g, 132, 200, "\uE001", "Cancel", kInkSoft, 0.4f);
}

void LockScene::drawBottom(Gfx& g)
{
    const float sx = shake_ > 0 ? sinf(shake_ * 60) * 8 * (shake_ / 0.4f) : 0;

    if (type_ == lock::Pin) {
        // Entered digits as dots
        const int n = (int)entry_.size();
        const int slots = std::max(kMinPin, n);
        for (int i = 0; i < slots; i++) {
            const float cx = 160 + sx + (i - (slots - 1) * 0.5f) * 22;
            if (i < n) g.circle(cx, 30, 7, kAccentDeep);
            else g.ring(cx, 30, 5.5f, 7, inkA(0x50));
        }
        for (int k = 0; k < 12; k++) {
            const float x = kPadX + (k % 3) * (kKeyW + kKeyGap), y = kPadY + (k / 3) * (kKeyH + kKeyGap);
            const bool special = k == 9 || k == 11;
            focus::add(x, y, kKeyW, kKeyH);
            if (k == 11) drawButton(g, x, y, kKeyW, kKeyH, "OK", heldKey_ == k, kAccentDeep);
            else {
                g.roundRect(x, y + 2, kKeyW, kKeyH, 10, kShadow);
                g.roundRect(x, y, kKeyW, kKeyH, 10, heldKey_ == k ? ui(hex(0xDCE6EF)) : ui(hex(0xFFFFFF, 0xF0)));
                g.text(kKeys[k], x + kKeyW * 0.5f, y + (kKeyH - g.lineHeight(special ? 0.5f : 0.75f)) * 0.5f,
                       special ? 0.5f : 0.75f, special ? kInkSoft : kInk, Align::Center);
            }
        }
        return;
    }

    // Pattern: connecting lines, then dots.
    const u32 lineColor = message_.empty() ? fade(kAccent, 0.8f) : fade(kDanger, 0.8f);
    for (size_t i = 1; i < dots_.size(); i++)
        g.line(dotX(dots_[i - 1]) + sx, dotY(dots_[i - 1]), dotX(dots_[i]) + sx, dotY(dots_[i]), 6, lineColor);
    if (tracing_ && !dots_.empty())
        g.line(dotX(dots_.back()) + sx, dotY(dots_.back()), fingerX_, fingerY_, 6, fade(lineColor, 0.5f));
    for (int d = 0; d < 9; d++) {
        bool on = false;
        for (int x : dots_) on |= x == d;
        const float cx = dotX(d) + sx, cy = dotY(d);
        if (on) g.circle(cx, cy, 16, fade(kAccent, 0.25f));
        g.circle(cx, cy, 7, on ? kAccentDeep : inkA(0x60));
    }
    g.text(mode_ == Setup && first_.empty() ? "Connect at least 4 dots" : "", 160, 218, 0.42f, kInkSoft, Align::Center);
}
