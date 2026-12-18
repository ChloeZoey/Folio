#include "scenes/LockScene.hpp"

#include <3ds.h>
#include <cmath>
#include <cstdio>

#include "core/App.hpp"
#include "core/Clipboard.hpp"
#include "core/Clock.hpp"
#include "core/Date.hpp"
#include "core/Input.hpp"
#include "core/Sound.hpp"
#include "ui/BigClock.hpp"
#include "ui/Focus.hpp"
#include "ui/Gfx.hpp"
#include "ui/Icons.hpp"
#include "ui/InputMethod.hpp"
#include "ui/Theme.hpp"
#include "ui/Widgets.hpp"

using namespace theme;

namespace {
constexpr int kMinPin = 4, kMaxPin = 8, kMinDots = 4;
constexpr int kMinPassword = 4, kMaxPassword = 64;
// Password bar above the keyboard: the masked field, Show and OK.
constexpr float kBarY = imbar::kY, kBarH = imbar::kH;
constexpr float kOkW = 48, kOkX = 320 - 4 - kOkW, kShowW = 48, kShowX = kOkX - 4 - kShowW;
constexpr float kFieldX = 4, kFieldW = kShowX - 4 - kFieldX;
// Paste (when the clipboard has something) goes left of Show; the field shrinks.
constexpr float kPasteW = 52, kPasteX = kShowX - 4 - kPasteW;
float fieldW() { return clipboard::empty() ? kFieldW : kPasteX - 4 - kFieldX; }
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
    if (mode_ == Unlock) {
        lock::setShowing(true);
        // Locking empties the clipboard: whoever is at the lock screen can't
        // paste (and Show) what was copied.
        clipboard::clear();
    }
    if (type_ == lock::Password) keyboard_ = createPasswordKeyboard();
    // Room for the longest entry up front: typing never moves it (and
    // dots_ never moves: a pattern uses each of the 9 dots once at most).
    entry_.reserve(kMaxPassword > kMaxPin ? kMaxPassword : kMaxPin);
    dots_.reserve(9);
}

LockScene::~LockScene()
{
    if (mode_ == Unlock) lock::setShowing(false);
    clearEntry();   // entry_ and first_ also wipe themselves
    secmem::requestScrub();   // a shown password may still be in the frame's glyph buffers
}

void LockScene::clearEntry()
{
    entry_.wipe();
    entry_.reserve(kMaxPassword > kMaxPin ? kMaxPassword : kMaxPin);
    secmem::zero(dots_.data(), dots_.size() * sizeof(int));
    dots_.clear();
}

const char* LockScene::prompt() const
{
    const bool pin = type_ == lock::Pin;
    if (type_ == lock::Password) {
        if (mode_ == Setup) return first_.empty() ? "Choose a password" : "Type the password again";
        return "Type your password";
    }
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
    clearEntry();
    sound::play(Sfx::Error);
}

SecureString LockScene::patternString() const
{
    SecureString s;
    s.reserve(32);
    for (size_t i = 0; i < dots_.size(); i++) s += (i ? "-" : "") + std::to_string(dots_[i]);
    return s;
}

SecureString LockScene::currentSecret() const
{
    return type_ == lock::Pattern ? patternString() : entry_;
}

void LockScene::submit(App&)
{
    const SecureString secret = currentSecret();
    if (type_ == lock::Pin && (int)entry_.size() < kMinPin) { fail("Use at least 4 digits"); return; }
    if (type_ == lock::Password && mode_ == Setup && (int)entry_.size() < kMinPassword) {
        fail("Use at least 4 characters");
        return;
    }
    if (type_ == lock::Password && entry_.empty()) return;
    if (type_ == lock::Pattern && (int)dots_.size() < kMinDots) { fail("Connect at least 4 dots"); return; }

    if (mode_ == Setup) {
        if (first_.empty()) {
            first_ = secret;
            clearEntry();
            message_.clear();
            sound::play(Sfx::Tap);
        } else if (secret != first_) {
            first_.wipe();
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
    if (in.touchDown) { clearEntry(); tracing_ = true; message_.clear(); }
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
        const SecureString secret = currentSecret();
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
            fail(type_ == lock::Pin ? "Wrong PIN" : type_ == lock::Password ? "Wrong password" : "Wrong pattern");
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
    else if (type_ == lock::Password) updatePassword(app, in, dt);
    else updatePattern(app, in);
}

void LockScene::updatePassword(App& app, const Input& in, float dt)
{
    const bool canPaste = !clipboard::empty();
    heldBar_ = in.holdingIn(kShowX, kBarY, kShowW, kBarH) ? 0 : in.holdingIn(kOkX, kBarY, kOkW, kBarH) ? 1
             : (canPaste && in.holdingIn(kPasteX, kBarY, kPasteW, kBarH)) ? 2 : -1;
    if (canPaste && in.tappedIn(kPasteX, kBarY, kPasteW, kBarH)) {
        // Like typing it: printable characters only, up to the limit.
        for (char c : clipboard::text())
            if ((unsigned char)c >= 0x20 && c != 0x7F && (int)entry_.size() < kMaxPassword) entry_ += c;
        message_.clear();
        sound::play(Sfx::Tap);
        return;
    }
    if (in.tappedIn(kShowX, kBarY, kShowW, kBarH)) { reveal_ = !reveal_; sound::play(Sfx::Tap); return; }
    if (in.tappedIn(kOkX, kBarY, kOkW, kBarH)) { submit(app); return; }
    if (in.repeated(KEY_B) && !entry_.empty()) {
        entry_.pop_back();
        return;
    }
    std::vector<TextEvent> events;
    keyboard_->update(in, dt, events);
    for (const TextEvent& e : events) {
        switch (e.type) {
        case TextEvent::Insert:
            for (char c : e.text)   // the keyboard types ASCII; keep it printable
                if ((unsigned char)c >= 0x20 && c != 0x7F && (int)entry_.size() < kMaxPassword) entry_ += c;
            message_.clear();
            break;
        case TextEvent::Backspace:
            if (!entry_.empty()) entry_.pop_back();
            break;
        case TextEvent::Enter:
        case TextEvent::Done:
            submit(app);
            return;
        default: break;
        }
    }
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
    const char* head = mode_ == Unlock ? "Folio is locked" : (purpose_.empty() ? "Confirm it's you" : purpose_.c_str());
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

    if (type_ == lock::Password) {
        drawPassword(g, sx);
        return;
    }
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

void LockScene::drawPassword(Gfx& g, float sx)
{
    // The field: dots (or the text, with Show), newest at the right edge when it overflows.
    const float fx = kFieldX + sx;
    const float fw = fieldW();
    g.roundRect(fx, kBarY + 1.5f, fw, kBarH, 8, kShadow);
    g.roundRect(fx, kBarY, fw, kBarH, 8, ui(hex(0xFFFFFF, 0xF2)));
    const float inner = fw - 16, cy = kBarY + kBarH * 0.5f;
    if (entry_.empty()) {
        g.text(mode_ == Setup && first_.empty() ? "At least 4 characters" : "Password", fx + 8,
               cy - g.lineHeight(0.45f) * 0.5f, 0.45f, inkA(0x70));
    } else if (reveal_) {
        size_t start = 0;   // drop characters from the front until the rest fits
        while (start < entry_.size() && g.textWidth(entry_.c_str() + start, 0.5f) > inner) start++;
        g.text(entry_.c_str() + start, fx + 8, cy - g.lineHeight(0.5f) * 0.5f, 0.5f, kInk);
    } else {
        const int fit = (int)(inner / 12), n = (int)entry_.size();
        const int shown = std::min(n, fit);
        for (int i = 0; i < shown; i++) g.circle(fx + 8 + 5 + i * 12, cy, 4.5f, kAccentDeep);
    }
    if (!clipboard::empty()) drawButton(g, kPasteX, kBarY, kPasteW, kBarH, "Paste", heldBar_ == 2, kInkSoft);
    drawButton(g, kShowX, kBarY, kShowW, kBarH, reveal_ ? "Hide" : "Show", heldBar_ == 0, kInkSoft);
    focus::add(kShowX, kBarY, kShowW, kBarH);
    drawButton(g, kOkX, kBarY, kOkW, kBarH, "OK", heldBar_ == 1, kAccentDeep);
    focus::add(kOkX, kBarY, kOkW, kBarH);
    keyboard_->draw(g);
}
