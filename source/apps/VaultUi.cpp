#include "apps/VaultUi.hpp"

#include <3ds.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "apps/VaultFile.hpp"
#include "core/App.hpp"
#include "core/Clipboard.hpp"
#include "core/DebugOpen.hpp"
#include "core/Input.hpp"
#include "core/Settings.hpp"
#include "core/Sound.hpp"
#include "core/Storage.hpp"
#include "scenes/ActionSheetScene.hpp"
#include "scenes/DialogScene.hpp"
#include "ui/Focus.hpp"
#include "ui/Gfx.hpp"
#include "ui/InputMethod.hpp"
#include "ui/Theme.hpp"
#include "ui/Widgets.hpp"

using namespace theme;

namespace {
constexpr int kMaxPassword = 128;
// Password bar above the keyboard: the field, Show, ... (more) and OK.
constexpr float kBarY = imbar::kY, kBarH = imbar::kH;
constexpr float kOkW = 44, kOkX = 320 - 4 - kOkW;
constexpr float kMoreW = 34, kMoreX = kOkX - 4 - kMoreW;
constexpr float kShowW = 46;
constexpr float kPasteW = 50;   // left of Show while the clipboard has something
} // namespace

// ======================================================= VaultPasswordScene

VaultPasswordScene::VaultPasswordScene(AppVault& vault, Mode mode, std::string heading, IconId icon, u32 accent,
                                       Callback onDone, std::vector<VaultExtra> extras)
    : vault_(vault), mode_(mode), heading_(std::move(heading)), icon_(icon), accent_(accent),
      onDone_(std::move(onDone)), extras_(std::move(extras)), keyboard_(createPasswordKeyboard())
{
    // Room for the longest password up front: typing never moves it.
    entry_.reserve(kMaxPassword);
}

VaultPasswordScene::~VaultPasswordScene()
{
    // entry_ and first_ wipe themselves (SecureString); the shown password
    // may still be in the frame's glyph buffers.
    secmem::requestScrub();
}

void VaultPasswordScene::clearEntry() { entry_.wipe(); entry_.reserve(kMaxPassword); }

void VaultPasswordScene::finish(App& app, Outcome outcome, const std::string& secret)
{
    if (done_) return;
    done_ = true;
    app.pop();
    if (onDone_) onDone_(app, outcome, secret);
}

void VaultPasswordScene::fail(const std::string& message)
{
    message_ = message;
    shake_ = 0.4f;
    clearEntry();
    sound::play(Sfx::Error);
}

void VaultPasswordScene::submit(App& app)
{
    (void)app;
    if (entry_.empty()) return;
    if (mode_ == Create) {
        if (first_.empty()) {
            if ((int)entry_.size() < AppVault::kMinPassword) { fail("Use at least 8 characters"); return; }
            first_ = entry_;
            clearEntry();
            message_.clear();
            reveal_ = false;
            sound::play(Sfx::Tap);
        } else if (entry_ != first_) {
            first_.wipe();
            fail("Those didn't match. Start over.");
        } else {
            checking_ = 2;
        }
        return;
    }
    if (vault_.secondsBlocked() > 0) return;
    checking_ = 2;   // the slow check runs after a "Checking..." frame
}

void VaultPasswordScene::update(App& app, const Input& in, float dt)
{
    if (shake_ > 0) shake_ -= dt;
    if (checking_ > 0 && --checking_ == 0) {
        if (mode_ == Create) {
            const SecureString secret = entry_;
            finish(app, Outcome::Ok, secret);
            return;
        }
        if (mode_ == Check) {
            bool right = false;
            app.runBusy("Checking", [&](const Progress& p) { right = vault_.verify(entry_, p); });
            if (right) { sound::play(Sfx::Success); finish(app, Outcome::Ok, entry_); }
            else fail(vault_.secondsBlocked() > 0 ? "Too many tries" : "Wrong password");
            return;
        }
        AppVault::Result r = AppVault::Result::Wrong;
        app.runBusy("Unlocking", [&](const Progress& p) { r = vault_.unlock(entry_, p); });
        switch (r) {
        case AppVault::Result::Ok: sound::play(Sfx::Success); finish(app, Outcome::Ok, ""); break;
        case AppVault::Result::Wrong: fail("Wrong password"); break;
        case AppVault::Result::Throttled: fail("Too many tries"); break;
        case AppVault::Result::Damaged: fail("The file is damaged and can't be opened"); break;
        case AppVault::Result::Unreadable: fail("Folio's own encryption is locked"); break;
        case AppVault::Result::Missing: finish(app, Outcome::Cancelled, ""); break;
        }
        return;
    }
    if (checking_ > 0) return;

    if (in.pressed(KEY_SELECT) || (in.pressed(KEY_B) && entry_.empty())) {
        sound::play(Sfx::Close);
        finish(app, Outcome::Cancelled, "");
        return;
    }
    const float showX = extras_.empty() ? kMoreX + kMoreW - kShowW : kMoreX - 4 - kShowW;
    const bool canPaste = !clipboard::empty();
    const float pasteX = showX - 4 - kPasteW;
    held_ = in.holdingIn(showX, kBarY, kShowW, kBarH) ? 0
          : (!extras_.empty() && in.holdingIn(kMoreX, kBarY, kMoreW, kBarH)) ? 1
          : in.holdingIn(kOkX, kBarY, kOkW, kBarH) ? 2
          : (canPaste && in.holdingIn(pasteX, kBarY, kPasteW, kBarH)) ? 3 : -1;
    if (canPaste && in.tappedIn(pasteX, kBarY, kPasteW, kBarH)) {
        // Like typing it: printable characters only, up to the limit.
        for (char c : clipboard::text())
            if ((unsigned char)c >= 0x20 && c != 0x7F && (int)entry_.size() < kMaxPassword) entry_ += c;
        message_.clear();
        sound::play(Sfx::Tap);
        return;
    }
    if (in.tappedIn(showX, kBarY, kShowW, kBarH)) { reveal_ = !reveal_; sound::play(Sfx::Tap); return; }
    if (in.tappedIn(kOkX, kBarY, kOkW, kBarH)) { submit(app); return; }
    if (!extras_.empty() && in.tappedIn(kMoreX, kBarY, kMoreW, kBarH)) {
        std::vector<std::string> labels;
        for (const VaultExtra& e : extras_) labels.push_back(e.label);
        sound::play(Sfx::Open);
        app.push(std::make_unique<ActionSheetScene>(vault_.appName(), labels, [this](App& a, int pick) {
            if (pick < 0 || pick >= (int)extras_.size()) return;
            const VaultExtra extra = extras_[pick];
            extra.run(a);
            if (extra.closes) finish(a, Outcome::Cancelled, "");   // after: the gate sees what was picked
        }));
        return;
    }
    if (in.repeated(KEY_B) && !entry_.empty()) { entry_.pop_back(); return; }
    if (in.pressed(KEY_START)) { submit(app); return; }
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
        case TextEvent::Done: submit(app); return;
        case TextEvent::Cancel: sound::play(Sfx::Close); finish(app, Outcome::Cancelled, ""); return;
        default: break;
        }
    }
}

void VaultPasswordScene::drawTop(Gfx& g)
{
    g.setDepth(depth::kPanel);
    drawPanel(g, 24, 30, 352, 196);
    g.setDepth(depth::kContent);
    g.circle(62, 70, 24, accent_);
    drawIcon(g, icon_, 62, 70, 30, kWhite, accent_);
    g.textFit(heading_.c_str(), 98, 50, 266, 0.62f, kInk);

    std::string prompt;
    if (mode_ == Create) prompt = first_.empty() ? "Choose a password (at least 8 characters)" : "Type it again to confirm";
    else prompt = "Type the password for " + std::string(vault_.appName());
    u32 color = kInkSoft;
    if (checking_ > 0) prompt = mode_ == Create ? "Saving..." : "Checking...";
    else if (mode_ != Create && vault_.secondsBlocked() > 0) {
        char buf[64];
        snprintf(buf, sizeof buf, "Too many tries. Wait %d s", vault_.secondsBlocked());
        prompt = buf;
        color = kDanger;
    } else if (!message_.empty()) {
        prompt = message_;
        color = kDanger;
    }
    g.textFit(prompt.c_str(), 98, 78, 266, 0.46f, color);

    float y = mode_ == Create ? 100 : 108;
    if (mode_ == Create) {
        if (first_.empty()) {
            const int s = vaultfile::strength(entry_);
            static const u32 kColors[5] = {hex(0x8E9AA6), kDanger, hex(0xE0A11B), kGood, kGood};
            g.text("Strength:", 44, y, 0.46f, kInkSoft);
            for (int i = 0; i < 4; i++)
                g.roundRect(118 + i * 34, y + 6, 30, 6, 3, i < s ? kColors[s] : inkA(0x20));
            g.text(entry_.empty() ? "" : vaultfile::strengthName(s), 262, y, 0.46f, entry_.empty() ? kInkSoft : kColors[s]);
            y += 24;
        }
        g.textWrapped("A long password is best: someone with a copy of the SD card can try guesses on a computer. "
                      "Make it different from your screen lock and your other apps' passwords.",
                      44, y, 0.42f, kInkSoft, 316);
        g.textWrapped("If you forget it, what's inside can't be recovered by anyone.", 44, y + 52, 0.44f, kDanger, 316);
    } else {
        g.textWrapped(mode_ == Unlock ? "Asked every time you open it, and again after the console sleeps or after "
                                        "2 minutes without a tap or button press."
                                      : "Confirm it's you before the change.",
                      44, y, 0.42f, kInkSoft, 316);
        if (!extras_.empty()) g.text("More (…): generator, forgotten password", 44, y + 44, 0.42f, kInkSoft);
    }
    drawPrompt(g, 44, 204, "", "Cancel", kInkSoft, 0.4f);
}

void VaultPasswordScene::drawBottom(Gfx& g)
{
    const float sx = shake_ > 0 ? sinf(shake_ * 60) * 8 * (shake_ / 0.4f) : 0;
    const float showX = extras_.empty() ? kMoreX + kMoreW - kShowW : kMoreX - 4 - kShowW;
    const bool canPaste = !clipboard::empty();
    const float pasteX = showX - 4 - kPasteW;
    const float fieldX = 4 + sx, fieldW = (canPaste ? pasteX : showX) - 8;
    g.roundRect(fieldX, kBarY + 1.5f, fieldW, kBarH, 8, kShadow);
    g.roundRect(fieldX, kBarY, fieldW, kBarH, 8, ui(hex(0xFFFFFF, 0xF2)));
    const float inner = fieldW - 16, cy = kBarY + kBarH * 0.5f;
    if (entry_.empty()) {
        g.text(mode_ == Create && first_.empty() ? "At least 8 characters" : "Password", fieldX + 8,
               cy - g.lineHeight(0.45f) * 0.5f, 0.45f, inkA(0x70));
    } else if (reveal_) {
        size_t start = 0;
        while (start < entry_.size() && g.textWidth(entry_.c_str() + start, 0.5f) > inner) start++;
        g.text(entry_.c_str() + start, fieldX + 8, cy - g.lineHeight(0.5f) * 0.5f, 0.5f, kInk);
    } else {
        const int fit = (int)(inner / 12), n = (int)entry_.size();
        for (int i = 0; i < std::min(n, fit); i++) g.circle(fieldX + 13 + i * 12, cy, 4.5f, accent_);
    }
    if (canPaste) drawButton(g, pasteX, kBarY, kPasteW, kBarH, "Paste", held_ == 3, kInkSoft);
    drawButton(g, showX, kBarY, kShowW, kBarH, reveal_ ? "Hide" : "Show", held_ == 0, kInkSoft);
    focus::add(showX, kBarY, kShowW, kBarH);
    if (!extras_.empty()) {
        drawButton(g, kMoreX, kBarY, kMoreW, kBarH, "…", held_ == 1, kInkSoft);
        focus::add(kMoreX, kBarY, kMoreW, kBarH);
    }
    drawButton(g, kOkX, kBarY, kOkW, kBarH, "OK", held_ == 2, accent_);
    focus::add(kOkX, kBarY, kOkW, kBarH);
    keyboard_->draw(g);
}

// ======================================================== VaultWarningScene

namespace {
constexpr float kTextX = 14, kTextY = 6, kTextW = 284, kTextH = 192;
constexpr float kBtnY = 202, kBtnH = 32;
}

VaultWarningScene::VaultWarningScene(std::string heading, IconId icon, u32 accent, std::vector<WarnSection> sections,
                                     bool mustRead, Callback onDone, std::vector<VaultExtra> extras)
    : heading_(std::move(heading)), icon_(icon), accent_(accent), sections_(std::move(sections)), mustRead_(mustRead),
      onDone_(std::move(onDone)), extras_(std::move(extras))
{
    readToEnd_ = !mustRead_;
}

void VaultWarningScene::layout(Gfx& g)
{
    if (!lines_.empty()) return;
    float y = 0;
    auto wrap = [&](const std::string& text, float scale, bool heading) {
        size_t start = 0;
        while (start <= text.size()) {
            size_t nl = text.find('\n', start);
            if (nl == std::string::npos) nl = text.size();
            std::string para = text.substr(start, nl - start);
            std::string line;
            size_t i = 0;
            while (i <= para.size()) {
                size_t sp = para.find(' ', i);
                if (sp == std::string::npos) sp = para.size();
                const std::string word = para.substr(i, sp - i);
                const std::string trial = line.empty() ? word : line + " " + word;
                if (!line.empty() && g.textWidth(trial.c_str(), scale) > kTextW - 8) {
                    lines_.push_back({line, scale, heading, y});
                    y += g.lineHeight(scale);
                    line = word;
                } else {
                    line = trial;
                }
                i = sp + 1;
            }
            lines_.push_back({line, scale, heading, y});
            y += g.lineHeight(scale);
            start = nl + 1;
        }
    };
    for (const WarnSection& s : sections_) {
        if (s.heading && *s.heading) wrap(s.heading, 0.52f, true);
        wrap(s.body, 0.44f, false);
        y += 8;
    }
    contentH_ = y;
}

void VaultWarningScene::finish(App& app, bool ack)
{
    if (done_) return;
    done_ = true;
    sound::play(ack ? Sfx::Success : Sfx::Close);
    app.pop();
    if (onDone_) onDone_(app, ack);
}

void VaultWarningScene::update(App& app, const Input& in, float dt)
{
    const float maxScroll = std::max(0.0f, contentH_ - kTextH);
    // Drag with momentum; D-pad / Circle Pad scroll.
    if (in.touchDown && in.touchIn(0, 0, 320, kBtnY - 2)) { lastTouchY_ = in.y; velocity_ = 0; }
    if (in.touching && in.startedIn(0, 0, 320, kBtnY - 2)) {
        const float dy = (float)(lastTouchY_ - in.y);
        scroll_ += dy;
        velocity_ = dt > 0 ? dy / dt : 0;
        lastTouchY_ = in.y;
    } else if (fabsf(velocity_) > 1) {
        scroll_ += velocity_ * dt;
        velocity_ *= powf(0.02f, dt);
    }
    if (in.held & (KEY_DDOWN | KEY_CPAD_DOWN)) scroll_ += 240 * dt;
    if (in.held & (KEY_DUP | KEY_CPAD_UP)) scroll_ -= 240 * dt;
    scroll_ = std::clamp(scroll_, 0.0f, maxScroll);
    if (contentH_ > 0 && scroll_ >= maxScroll - 2) readToEnd_ = true;

    const bool twoButtons = mustRead_ || !extras_.empty();
    const float okX = twoButtons ? 164 : 90, okW = twoButtons ? 148 : 140;
    held_ = in.holdingIn(okX, kBtnY, okW, kBtnH) ? 0 : (twoButtons && in.holdingIn(8, kBtnY, 148, kBtnH)) ? 1 : -1;
    if (readToEnd_ && (in.tappedIn(okX, kBtnY, okW, kBtnH) || (in.pressed(KEY_A) && maxScroll <= scroll_ + 2))) {
        finish(app, true);
        return;
    }
    if (twoButtons && in.tappedIn(8, kBtnY, 148, kBtnH)) {
        if (!extras_.empty()) { sound::play(Sfx::Open); extras_[0].run(app); }
        else finish(app, false);
        return;
    }
    if (in.tappedIn(okX, kBtnY, okW, kBtnH) && !readToEnd_) sound::play(Sfx::Error);
    if (in.pressed(KEY_B)) finish(app, !mustRead_);
}

void VaultWarningScene::drawTop(Gfx& g)
{
    g.setDepth(depth::kPanel);
    drawPanel(g, 24, 30, 352, 196);
    g.setDepth(depth::kContent);
    g.circle(66, 76, 26, accent_);
    drawIcon(g, icon_, 66, 76, 32, kWhite, accent_);
    g.textFit(heading_.c_str(), 104, 56, 260, 0.68f, kInk);
    g.text(mustRead_ ? "Please read this before you use it." : "On the touch screen.", 104, 86, 0.46f, kInkSoft);
    const float maxScroll = std::max(1.0f, contentH_ - kTextH);
    const float f = contentH_ <= kTextH ? 1.0f : std::clamp(scroll_ / maxScroll, 0.0f, 1.0f);
    g.roundRect(44, 132, 312, 8, 4, inkA(0x18));
    g.roundRect(44, 132, std::max(8.0f, 312 * f), 8, 4, readToEnd_ ? kGood : accent_);
    g.textWrapped(readToEnd_ ? (mustRead_ ? "Thanks. Tap \"I understand\" to go on." : "That's all of it.")
                             : mustRead_ ? "Scroll the text on the touch screen to the end (drag it, or the D-Pad), then "
                                           "tap \"I understand\"."
                                         : "There's more: scroll the touch screen (drag it, or the D-Pad).",
                  44, 150, 0.46f, kInkSoft, 312);
    if (mustRead_) drawPrompt(g, 44, 204, "", "Leave", kInkSoft, 0.4f);
}

void VaultWarningScene::drawBottom(Gfx& g)
{
    layout(g);
    g.roundRect(6, 4, 308, kTextH + 4, 10, ui(hex(0xFFFFFF, 0xC8)));
    g.clip(kTextX, kTextY, kTextW, kTextH);
    for (const Line& l : lines_) {
        const float y = kTextY + l.y - scroll_;
        if (y + 20 < kTextY || y > kTextY + kTextH) continue;
        g.text(l.text.c_str(), kTextX, y, l.scale, l.heading ? accent_ : kInk);
    }
    g.unclip();
    if (contentH_ > kTextH) {
        const float barH = std::max(14.0f, kTextH * kTextH / contentH_);
        const float barY = kTextY + (kTextH - barH) * (scroll_ / (contentH_ - kTextH));
        g.roundRect(306, barY, 3, barH, 1.5f, inkA(0x40));
    }
    const bool twoButtons = mustRead_ || !extras_.empty();
    const float okX = twoButtons ? 164 : 90, okW = twoButtons ? 148 : 140;
    if (twoButtons) {
        drawButton(g, 8, kBtnY, 148, kBtnH, !extras_.empty() ? extras_[0].label.c_str() : "Not now", held_ == 1,
                   kInkSoft);
    }
    drawButton(g, okX, kBtnY, okW, kBtnH, mustRead_ ? "I understand" : "Close", held_ == 0,
               readToEnd_ ? accent_ : hex(0x9AA6B2));
}

// ================================================================ VaultGate

VaultGate::VaultGate(GateSpec spec) : spec_(std::move(spec))
{
    // Whenever the vault closes (idle, sleep, HOME, Lock now), the data is
    // wiped at once, even while another screen is on top.
    vault().setOnLock(spec_.onClose);
}

VaultGate::~VaultGate()
{
    AppVault& v = vault();
    v.setOnLock(nullptr);
    if (v.isOpen()) {
        v.close();
        if (spec_.onClose) spec_.onClose();
    } else if (wasOpen_ && spec_.onClose) {
        spec_.onClose();
    }
}

std::vector<VaultExtra> VaultGate::extras()
{
    std::vector<VaultExtra> e = spec_.extras;
    e.push_back({"Forgot the password?", [this](App&) { forgot_ = true; }, true});
    return e;
}

void VaultGate::opened()
{
    wasOpen_ = true;
    if (spec_.onOpen) spec_.onOpen();
}

bool VaultGate::ready() const
{
    if (spec_.optional && !vault().onCard() && !vault().isOpen()) return true;
    return vault().isOpen();
}

bool VaultGate::update(App& app, const Input& in)
{
    AppVault& v = vault();
    if (leave_) {
        leave_ = false;
        app.pop();
        return false;
    }
    if (forgot_ && !asking_) {
        forgot_ = false;
        deleteEverything(app);
        return false;
    }
    if (asking_) return false;
    const std::string name = v.appName();
    if (v.isOpen()) {
        const bool input = in.down || in.touching || in.held;
        if (v.keepAlive(input)) return true;
    }
    if (wasOpen_) {   // closed (the data was wiped then too: AppVault's onLock)
        wasOpen_ = false;
        if (spec_.onClose) spec_.onClose();
        // Idle, sleep or HOME: say so, and ask again.
        if (v.takeLockedItself()) app.toast((name + " locked itself").c_str());
    }
    if (spec_.optional && !v.onCard()) return true;   // not protected

    // Debug screenshots: sample data without a password (never saved), unless
    // the flags ask for one of the screens.
    const bool demo = debugDemo();
    if (spec_.warned && !*spec_.warned && !spec_.warning.empty() && (!demo || debugFlag("/warning"))) {
        asking_ = true;
        sound::play(Sfx::Open);
        app.push(std::make_unique<VaultWarningScene>("Before you use " + name, spec_.icon, spec_.accent,
            spec_.warning, true, [this, demo](App& a, bool ack) {
                asking_ = false;
                if (!ack) { leave_ = true; return; }
                *spec_.warned = true;
                if (!demo) settings().save();
            }, spec_.extras));
        return false;
    }
    if (demo && !debugFlag("/setup") && !debugFlag("/unlock")) {
        v.openDemo();
        opened();
        return true;
    }
    if ((!v.onCard() && !debugFlag("/unlock")) || debugFlag("/setup")) {
        asking_ = true;
        app.push(std::make_unique<VaultPasswordScene>(v, VaultPasswordScene::Create, "Choose a password for " + name,
            spec_.icon, spec_.accent, [this, demo](App& a, VaultPasswordScene::Outcome o, const std::string& secret) {
                asking_ = false;
                if (o != VaultPasswordScene::Outcome::Ok) { leave_ = true; return; }
                if (demo) { leave_ = true; return; }
                bool made = false;
                a.runBusy("Setting up", [&](const Progress& p) { made = vault().create(secret, spec_.emptyText, p); });
                if (!made) { a.toast("Couldn't save. Nothing was changed."); leave_ = true; return; }
                sound::play(Sfx::Success);
                opened();
            }, spec_.extras));
        return false;
    }
    asking_ = true;
    app.push(std::make_unique<VaultPasswordScene>(v, VaultPasswordScene::Unlock, name + " is locked", spec_.icon,
        spec_.accent, [this](App&, VaultPasswordScene::Outcome o, const std::string&) {
            asking_ = false;
            if (o != VaultPasswordScene::Outcome::Ok || !vault().isOpen()) {
                if (!forgot_) leave_ = true;
                return;
            }
            opened();
        }, extras()));
    return false;
}

void VaultGate::drawLockedTop(Gfx& g) const
{
    g.setDepth(depth::kPanel);
    drawPanel(g, 60, 60, 280, 120);
    g.setDepth(depth::kContent);
    drawIcon(g, IconId::Lock, 200, 96, 34, spec_.accent, ui(hex(0xF8FAFC)));
    g.text((std::string(vault().appName()) + " is locked").c_str(), 200, 124, 0.56f, kInk, Align::Center);
    g.text("It has its own password", 200, 148, 0.44f, kInkSoft, Align::Center);
}

void VaultGate::drawLockedBottom(Gfx& g) const
{
    drawIcon(g, IconId::Lock, 160, 100, 40, inkA(0x50), ui(hex(0xEEF3F8)));
}

void VaultGate::showWarning(App& app)
{
    if (spec_.warning.empty()) return;
    sound::play(Sfx::Open);
    app.push(std::make_unique<VaultWarningScene>("About " + std::string(vault().appName()), spec_.icon, spec_.accent,
                                                 spec_.warning, false, nullptr));
}

void VaultGate::changePassword(App& app)
{
    AppVault& v = vault();
    if (!v.isOpen()) return;
    const std::string name = v.appName();
    sound::play(Sfx::Open);
    app.push(std::make_unique<VaultPasswordScene>(v, VaultPasswordScene::Check, "Current password for " + name,
        spec_.icon, spec_.accent, [this, name](App& a, VaultPasswordScene::Outcome o, const std::string&) {
            if (o != VaultPasswordScene::Outcome::Ok) return;
            a.push(std::make_unique<VaultPasswordScene>(vault(), VaultPasswordScene::Create, "New password for " + name,
                spec_.icon, spec_.accent, [this](App& b, VaultPasswordScene::Outcome o2, const std::string& secret) {
                    if (o2 != VaultPasswordScene::Outcome::Ok || !vault().isOpen()) return;
                    bool ok = false;
                    b.runBusy("Re-encrypting", [&](const Progress& p) { ok = vault().changePassword(secret, p); });
                    if (ok) { sound::play(Sfx::Success); b.toast("Password changed"); }
                    else b.toast("Couldn't change it. The old password still works.");
                }));
        }));
}

void VaultGate::deleteEverything(App& app)
{
    const std::string name = vault().appName();
    sound::play(Sfx::Open);
    app.push(std::make_unique<DialogScene>("Delete everything in " + name + "?",
        "Without the password nobody can open it, not even Folio. This deletes all of " + name +
        "'s contents for good, so you can start over with a new password.",
        "Delete all", "Cancel", [this, name](App& a, bool ok) {
            if (!ok) { leave_ = !ready(); return; }
            a.push(std::make_unique<DialogScene>("Are you sure?",
                "Everything in " + name + " will be gone. This can't be undone.", "Delete", "Keep it",
                [this, name](App& b, bool sure) {
                    if (!sure) { leave_ = !ready(); return; }
                    vault().removeFile();
                    if (spec_.onClose) spec_.onClose();
                    wasOpen_ = false;
                    sound::play(Sfx::Close);
                    b.toast((name + " was emptied").c_str());
                    if (!spec_.optional) leave_ = true;   // a new password is chosen next time
                }, true));
        }, true));
}

void VaultGate::protect(App& app)
{
    if (!spec_.optional || isProtected()) return;
    const std::string name = vault().appName();
    sound::play(Sfx::Open);
    app.push(std::make_unique<DialogScene>("Protect " + name + " with a password?",
        name + " will ask for its own password every time you open it, and stays hidden from Find, the home screen "
        "and Transfer. If you forget it, the data can't be recovered by anyone.",
        "Continue", "Cancel", [this, name](App& a, bool ok) {
            if (!ok) return;
            a.push(std::make_unique<VaultPasswordScene>(vault(), VaultPasswordScene::Create,
                "Choose a password for " + name, spec_.icon, spec_.accent,
                [this, name](App& b, VaultPasswordScene::Outcome o, const std::string& secret) {
                    if (o != VaultPasswordScene::Outcome::Ok) return;
                    if (debugDemo()) { b.toast("Not in the demo"); return; }
                    bool done = false;
                    b.runBusy("Protecting", [&](const Progress& p) {
                        const SecureString text = spec_.dump();
                        // The protected copy is written and read back first;
                        // only then is the plain file removed.
                        done = !text.empty() && vault().create(secret, text, p);
                        if (done) {
                            storage::removeFile(storage::path(spec_.plainFile));
                            storage::flush();
                        }
                    });
                    if (!done) { b.toast("Couldn't protect it. Nothing was changed."); return; }
                    sound::play(Sfx::Success);
                    opened();
                    b.toast((name + " is protected with a password").c_str());
                }));
        }));
}

void VaultGate::unprotect(App& app)
{
    AppVault& v = vault();
    if (!spec_.optional || !v.isOpen()) return;
    const std::string name = v.appName();
    sound::play(Sfx::Open);
    app.push(std::make_unique<DialogScene>("Remove the password?",
        name + " will be stored like your other data again: encrypted only if Folio's data encryption is on, and "
        "shown in Find, the home screen and Transfer.",
        "Remove", "Cancel", [this, name](App& a, bool ok) {
            if (!ok) return;
            a.push(std::make_unique<VaultPasswordScene>(vault(), VaultPasswordScene::Check, "Password for " + name,
                spec_.icon, spec_.accent, [this, name](App& b, VaultPasswordScene::Outcome o, const std::string&) {
                    if (o != VaultPasswordScene::Outcome::Ok || !vault().isOpen()) return;
                    bool done = false;
                    b.runBusy("Removing the password", [&](const Progress&) {
                        SecureString text;
                        // The plain copy is written and read back before the
                        // protected file is removed.
                        done = vault().read(text) && spec_.writePlain(text);
                        if (done) done = vault().removeFile();
                    });
                    if (!done) { b.toast("Couldn't remove it. Nothing was changed."); return; }
                    wasOpen_ = false;
                    if (spec_.onClose) spec_.onClose();   // reload from the plain file
                    sound::play(Sfx::Success);
                    b.toast(("Password removed from " + name).c_str());
                }));
        }));
}

// =============================================================== warnings

std::vector<WarnSection> passwordsWarning()
{
    return {
        {"", "Please read this. It's honest about what Passwords can and can't do."},
        {"Its own password, and a second layer",
         "Passwords is encrypted with a password of its own, which you choose next. Someone who copies the SD card "
         "can try guesses on a computer as fast as they like, so the protection depends mainly on that password: "
         "make it long. Turning on Folio's screen lock and data encryption (Settings) adds a second layer, which is "
         "recommended."},
        {"If you forget it", "Nobody can recover what's inside, not even Folio. There is no reset."},
        {"The 3DS is old hardware",
         "The Nintendo 3DS is no longer supported and has no secure chip for keeping secrets. Its system software has "
         "known security holes, and running homebrew (like Folio) means any other homebrew app can read the SD card "
         "and the console's memory."},
        {"A hobby app",
         "Folio is a hobby project. Its password manager has had little testing and no security audit. Bugs could "
         "lose your passwords or expose them."},
        {"Anyone who can see the screens",
         "can see a password you reveal. Show passwords only when nobody is looking."},
        {"Keep another copy",
         "Keep important passwords and 2FA recovery codes somewhere else too. Don't make this the only place they "
         "live."},
        {"Best for low-stakes accounts",
         "Use it for things like library cards, forums and game accounts, not your bank, your main email or your "
         "other password manager."},
        {"Locks itself",
         "Passwords asks for its password every time you open it, and again after the console sleeps or goes to the "
         "HOME Menu, or after 2 minutes without a tap or button press."},
    };
}

std::vector<WarnSection> codesWarning()
{
    return {
        {"", "Please read this. 2FA Codes makes the 6- or 8-digit sign-in codes that an authenticator app on a "
             "phone would."},
        {"Codes come from the 3DS clock",
         "A code is worked out from a secret and the current time. The 3DS has no network time: if its clock is off "
         "by more than about 30 seconds, the codes will be wrong."},
        {"Set your time zone",
         "Folio needs the time zone the 3DS clock is set to (Settings, Your time zone) to work out UTC. Daylight "
         "saving matters: when the clocks change, change the time zone setting or the 3DS clock to match."},
        {"Check it against a phone",
         "2FA Codes shows the time in UTC. Compare it with a phone. If it's off, fix the clock in the 3DS System "
         "Settings, or use Clock correction in this app's menu."},
        {"Never your only 2FA",
         "Don't rely on 3DS codes as your only second factor. Keep each account's recovery codes somewhere safe, away "
         "from the 3DS, so losing it (or a wrong clock) can't lock you out."},
        {"Its own password",
         "2FA Codes is encrypted with a password of its own, which you choose next. Someone with a copy of the SD "
         "card can guess offline, so make it long. Folio's screen lock and data encryption add a second layer "
         "(recommended). Forget the password and the secrets are gone for good."},
        {"Old hardware, hobby app",
         "The 3DS has no secure chip and known security holes; any homebrew app can read the SD card and memory. "
         "Folio is a hobby app with little testing and no security audit. Use it for low-stakes accounts."},
        {"Locks itself",
         "It asks for its password every time you open it, and again after the console sleeps or goes to the HOME "
         "Menu, or after 2 minutes without a tap or button press."},
    };
}
