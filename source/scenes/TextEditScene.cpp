#include "scenes/TextEditScene.hpp"

#include <3ds.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "core/App.hpp"
#include "core/Settings.hpp"
#include "core/Sound.hpp"
#include "core/Utf8.hpp"
#include "core/Input.hpp"
#include "ui/Focus.hpp"
#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"
#include "ui/Widgets.hpp"

using namespace theme;

namespace {
constexpr float kTextX = 26, kTextY = 52, kTextW = 348, kTextH = 172;
constexpr float kScale = 0.62f;
using imbar::kCancelX;
using imbar::kSwitchX;
using imbar::kDoneX;
constexpr float kBarY = imbar::kY, kBarH = imbar::kH, kBtnW = imbar::kBtnW;
// The Circle Pad moves the button highlight over the keys and suggestions
// (the D-pad keeps moving the text cursor).
constexpr u32 kHighlightKeys = KEY_CPAD_UP | KEY_CPAD_DOWN | KEY_CPAD_LEFT | KEY_CPAD_RIGHT;

InputMethodId savedMethod()
{
    const int m = settings().inputMethod;
    return m >= 0 && m < kInputMethodCount ? (InputMethodId)m : InputMethodId::Keyboard;
}
}

TextEditScene::TextEditScene(std::string title, std::string initial, Mode mode, size_t maxChars,
                             Callback onClose)
    : title_(std::move(title)), text_(std::move(initial)), mode_(mode), maxChars_(maxChars),
      onClose_(std::move(onClose)), im_(createInputMethod(savedMethod()))
{
    if (mode_ == SingleLine) text_.erase(std::remove(text_.begin(), text_.end(), '\n'), text_.end());
    cursor_ = text_.size();
    updateAutoCaps();
}

TextEditScene::~TextEditScene()
{
    // text_ and the layout's copy wipe themselves; the input method wipes
    // its own and the blocks they were in are zeroed as they are freed.
    if (privacy_ != Normal) secmem::requestScrub();
}

TextEditScene& TextEditScene::setPrivacy(Privacy p)
{
    privacy_ = p;
    if (p == Secret) im_ = createPasswordKeyboard();
    else if (p == Private) im_ = createPrivateInputMethod(savedMethod());
    else im_ = createInputMethod(savedMethod());
    updateAutoCaps();
    return *this;
}

TextEditScene& TextEditScene::setGuard(std::function<bool(const Input&)> guard)
{
    guard_ = std::move(guard);
    return *this;
}

void TextEditScene::updateAutoCaps()
{
    // Capitalize at the start, after a newline, or after ". " / "! " / "? ".
    size_t i = cursor_;
    while (i > 0 && text_[i - 1] == ' ') i--;
    const bool afterSpace = i < cursor_;
    bool cap = i == 0 || text_[i - 1] == '\n' ||
               (afterSpace && (text_[i - 1] == '.' || text_[i - 1] == '!' || text_[i - 1] == '?'));
    im_->setAutoCapitalize(cap);
    im_->setTextBefore(SecureString(text_.data(), cursor_));
}

void TextEditScene::insert(const std::string& s)
{
    if (utf8::length(text_) + utf8::length(s) > maxChars_) {
        sound::play(Sfx::Error);
        return;
    }
    text_.insert(cursor_, s);
    cursor_ += s.size();
}

void TextEditScene::finish(App& app, bool save)
{
    if (closed_) return;
    closed_ = true;
    sound::play(save ? Sfx::Success : Sfx::Close);
    app.pop();
    if (!save) {
        im_->finished(text_, false);
        if (onClose_) onClose_(app, false, text_);
        return;
    }
    // Saving teaches the input method your words and writes its learned set
    // (handwriting.json); with a big set that takes a moment, so it runs
    // behind the "Saving" popup (shown only if it's slow) instead of freezing.
    // Only that runs on the worker: the popup keeps drawing the scenes, so
    // the callback, which changes app data and the scene stack, runs here after.
    app.runBusy("Saving", [this](const Progress&) { im_->finished(text_, true); });
    if (onClose_) onClose_(app, true, text_);
}

void TextEditScene::moveVertical(const Gfx& g, int dir)
{
    layout_.update(g, text_, kTextW, kScale);
    if (goalX_ < 0) goalX_ = layout_.xOf(g, text_, cursor_);
    const int line = layout_.lineOf(cursor_) + dir;
    if (line < 0) cursor_ = 0;
    else if (line >= (int)layout_.lines().size()) cursor_ = text_.size();
    else cursor_ = layout_.offsetAt(g, text_, line, goalX_);
}

void TextEditScene::apply(App& app, const TextEvent& e)
{
    switch (e.type) {
    case TextEvent::Insert: insert(e.text); break;
    case TextEvent::Backspace:
        if (cursor_ > 0) {
            size_t p = utf8::prev(text_, cursor_);
            text_.erase(p, cursor_ - p);
            cursor_ = p;
        }
        break;
    case TextEvent::Enter:
        if (mode_ == SingleLine) finish(app, true);
        else insert("\n");
        break;
    case TextEvent::Left: cursor_ = utf8::prev(text_, cursor_); break;
    case TextEvent::Right: cursor_ = utf8::next(text_, cursor_); break;
    case TextEvent::Done: finish(app, true); return;
    case TextEvent::Cancel: finish(app, false); return;
    }
    goalX_ = -1;
    blink_ = 0;
}

void TextEditScene::update(App& app, const Input& raw, float dt)
{
    blink_ += dt;
    if (guard_ && !guard_(raw)) {
        finish(app, false);
        return;
    }

    // Button typing: A taps the highlighted key, suggestion or button, so
    // everything below sees it as a touch.
    nav_.setRects(focus::recorded());
    const Input in = nav_.filter(raw, true, kHighlightKeys);

    std::vector<TextEvent> events;
    im_->update(in, dt, events);

    // Physical buttons. Anything that moves on or closes first turns pending
    // input (handwriting ink) into text, so nothing is lost or misplaced.
    const bool done = in.pressed(KEY_START) || (in.pressed(KEY_A) && mode_ == SingleLine) ||
                      in.tappedIn(kDoneX, kBarY, kBtnW, kBarH);
    const u32 dpad = KEY_DLEFT | KEY_DRIGHT | KEY_DUP | KEY_DDOWN;
    if (done || in.repeated(dpad) || in.pressed(KEY_Y | KEY_X)) im_->flush(events);
    if (in.repeated(KEY_DLEFT)) events.push_back({TextEvent::Left, ""});
    if (in.repeated(KEY_DRIGHT)) events.push_back({TextEvent::Right, ""});
    if (in.repeated(KEY_B) && !im_->undoPending()) events.push_back({TextEvent::Backspace, ""});
    if (in.pressed(KEY_Y)) events.push_back({TextEvent::Insert, " "});
    if (in.pressed(KEY_X)) events.push_back({TextEvent::Enter, ""});
    if (in.pressed(KEY_SELECT)) events.push_back({TextEvent::Cancel, ""});

    held_ = in.holdingIn(kCancelX, kBarY, kBtnW, kBarH) ? 0 : in.holdingIn(kDoneX, kBarY, kBtnW, kBarH) ? 1
          : (privacy_ != Secret && in.holdingIn(kSwitchX, kBarY, kBtnW, kBarH)) ? 2 : -1;
    if (in.tappedIn(kCancelX, kBarY, kBtnW, kBarH)) events.push_back({TextEvent::Cancel, ""});
    if (done) events.push_back({TextEvent::Done, ""});

    // Switch keyboard <-> handwriting (remembered). Secret fields are keyboard only.
    if (privacy_ != Secret && in.tappedIn(kSwitchX, kBarY, kBtnW, kBarH)) {
        im_->flush(events);
        const int next = ((int)savedMethod() + 1) % kInputMethodCount;
        settings().inputMethod = next;
        settings().save();
        for (const TextEvent& e : events) apply(app, e);
        if (closed_) return;
        events.clear();
        im_ = privacy_ == Private ? createPrivateInputMethod((InputMethodId)next) : createInputMethod((InputMethodId)next);
        updateAutoCaps();
        sound::play(Sfx::Toggle);
    }

    for (const TextEvent& e : events) {
        apply(app, e);
        if (closed_) return;
    }

    if (in.repeated(KEY_DUP)) { moveVertical(app.gfx(), -1); blink_ = 0; }
    if (in.repeated(KEY_DDOWN)) { moveVertical(app.gfx(), 1); blink_ = 0; }
    if (!events.empty()) updateAutoCaps();
}

void TextEditScene::drawTop(Gfx& g)
{
    g.setDepth(depth::kPanel);
    g.rect(0, 0, Gfx::kTopW, Gfx::kH, ui(hex(0xE8EEF4, 0xE0)));   // hide the scene behind
    drawPanel(g, 12, 24, 376, 210);
    g.roundRect(13, 25, 374, 207, 9, ui(hex(0xFFFFFF, 0xF0)));
    g.setDepth(depth::kContent);
    g.text(title_.c_str(), 26, 30, 0.45f, kInkSoft);
    char count[24];
    snprintf(count, sizeof count, "%u / %u", (unsigned)utf8::length(text_), (unsigned)maxChars_);
    g.text(count, 374, 30, 0.42f, kInkSoft, Align::Right);
    g.rect(26, 47, 348, 1, inkA(0x14));

    layout_.update(g, text_, kTextW, kScale);
    const auto& lines = layout_.lines();
    const float lh = g.lineHeight(kScale);
    const int visible = (int)(kTextH / lh);
    const int curLine = layout_.lineOf(cursor_);

    // Keep the cursor line in view.
    if (curLine < scroll_) scroll_ = (float)curLine;
    if (curLine >= scroll_ + visible) scroll_ = (float)(curLine - visible + 1);
    const int first = (int)scroll_;

    if (text_.empty()) g.text(mode_ == MultiLine ? "Start typing..." : "Type here", kTextX, kTextY, kScale, fade(kInkSoft, 0.6f));
    for (int i = first; i < (int)lines.size() && i < first + visible; i++) {
        const auto& l = lines[i];
        const SecureString s(text_.data() + l.start, l.end - l.start);
        g.text(s.c_str(), kTextX, kTextY + (i - first) * lh, kScale, kInk);
    }

    // Cursor: solid while typing, blinking when idle.
    if (fmodf(blink_, 1.0f) < 0.6f) {
        const float cx = kTextX + layout_.xOf(g, text_, cursor_);
        const float cy = kTextY + (curLine - first) * lh;
        g.rect(cx, cy + 2, 2, lh - 2, kAccent);
    }

    if (lines.size() > (size_t)visible) {   // scroll indicator
        const float barH = std::max(12.0f, kTextH * visible / lines.size());
        const float barY = kTextY + (kTextH - barH) * (scroll_ / (lines.size() - visible));
        g.roundRect(380, barY, 3, barH, 1.5f, inkA(0x40));
    }
}

void TextEditScene::drawBottom(Gfx& g)
{
    g.rect(0, 0, Gfx::kBottomW, Gfx::kH, ui(hex(0xD5DEE7, 0xF4)));
    drawIconChip(g, kCancelX, kBarY, kBtnW, kBarH, IconId::Close, false, held_ == 0, kAccentDeep);
    // The switch shows the method it switches to.
    const bool toHand = (InputMethodId)(((int)savedMethod() + 1) % kInputMethodCount) == InputMethodId::Handwriting;
    if (privacy_ != Secret)
        drawIconChip(g, kSwitchX, kBarY, kBtnW, kBarH, toHand ? IconId::Pen : IconId::Keyboard, false, held_ == 2,
                     kAccentDeep);
    drawIconChip(g, kDoneX, kBarY, kBtnW, kBarH, IconId::Check, true, held_ == 1, kAccentDeep);
    im_->draw(g);
    nav_.draw(g);
}
