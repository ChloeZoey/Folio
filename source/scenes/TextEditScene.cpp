#include "scenes/TextEditScene.hpp"

#include <3ds.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "apps/LevelMath.hpp"
#include "core/Accel.hpp"
#include "core/App.hpp"
#include "core/Clipboard.hpp"
#include "core/Settings.hpp"
#include "core/Sound.hpp"
#include "core/Utf8.hpp"
#include "core/Input.hpp"
#include "scenes/ActionSheetScene.hpp"
#include "scenes/DialogScene.hpp"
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
using imbar::kEditX;
constexpr float kBarY = imbar::kY, kBarH = imbar::kH, kBtnW = imbar::kBtnW;
// The Circle Pad moves the button highlight over the keys and suggestions
// (the D-pad keeps moving the text cursor).
constexpr u32 kHighlightKeys = KEY_CPAD_UP | KEY_CPAD_DOWN | KEY_CPAD_LEFT | KEY_CPAD_RIGHT;

// The select panel (in place of the keyboard while selecting).
constexpr float kPadX = 6, kPadY = 40, kPadW = 308, kPadH = 88;
constexpr float kSelBtnY[3] = {134, 168, 204};
constexpr float kSelBtnH = 30, kSelBtnW = 74, kSelGap = 4;
constexpr float kCharStep = 9, kLineStep = 22;   // stylus travel per character / line on the panel
enum SelBtn { WordLeft, WordRight, SelWord, SelAll, Cut, Copy, Paste, Delete, Back, kSelBtns };
void selRect(int b, float& x, float& y, float& w, float& h)
{
    h = kSelBtnH;
    if (b == Back) { x = kPadX; y = kSelBtnY[2]; w = kPadW; h = 32; return; }
    x = kPadX + (b % 4) * (kSelBtnW + kSelGap);
    y = kSelBtnY[b / 4];
    w = kSelBtnW;
}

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
    if (settings().shakeToUndo) {
        accel::acquire();
        accel_ = true;
    }
}

TextEditScene::~TextEditScene()
{
    if (accel_) accel::release();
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

void TextEditScene::insert(const std::string& s, editmath::UndoHistory::Kind kind)
{
    if (utf8::length(text_) + utf8::length(s) > maxChars_) {
        sound::play(Sfx::Error);
        return;
    }
    undo_.before(text_, cursor_, kind, clock_);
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
    // A pasted password is never learned: the input method hears "not saved".
    app.runBusy("Saving", [this](const Progress&) { im_->finished(text_, !pastedSecret_); });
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
            undo_.before(text_, cursor_, editmath::UndoHistory::Deleting, clock_);
            text_.erase(p, cursor_ - p);
            cursor_ = p;
        }
        break;
    case TextEvent::Enter:
        if (mode_ == SingleLine) finish(app, true);
        else insert("\n");
        break;
    case TextEvent::Left: cursor_ = utf8::prev(text_, cursor_); undo_.breakStep(); break;
    case TextEvent::Right: cursor_ = utf8::next(text_, cursor_); undo_.breakStep(); break;
    case TextEvent::Done: finish(app, true); return;
    case TextEvent::Cancel: finish(app, false); return;
    }
    goalX_ = -1;
    blink_ = 0;
}

// ---------------------------------------------------------------- editing

void TextEditScene::startSelecting(size_t anchor, size_t cursor)
{
    selecting_ = true;
    anchor_ = std::min(anchor, text_.size());
    cursor_ = std::min(cursor, text_.size());
    dragX_ = dragY_ = 0;
    goalX_ = -1;
    undo_.breakStep();
}

void TextEditScene::openEditMenu(App& app)
{
    std::vector<int> ids;
    std::vector<std::string> labels;
    enum { Select, Word, All, PasteIt, Undo, Redo };
    auto add = [&](int id, const char* label) { ids.push_back(id); labels.push_back(label); };
    if (!text_.empty()) {
        add(Select, "Select...");
        add(Word, "Select word");
        add(All, "Select all");
    }
    if (!clipboard::empty()) add(PasteIt, clipboard::isSecret() ? "Paste (copied password)" : "Paste");
    if (undo_.canUndo()) add(Undo, "Undo");
    if (undo_.canRedo()) add(Redo, "Redo");
    if (ids.empty()) {
        app.toast("Nothing to select or paste yet");
        sound::play(Sfx::Error);
        return;
    }
    sound::play(Sfx::Open);
    app.push(std::make_unique<ActionSheetScene>("Edit", labels, [this, ids](App& a, int pick) {
        if (pick < 0 || pick >= (int)ids.size()) return;
        switch (ids[pick]) {
        case Select: startSelecting(cursor_, cursor_); break;
        case Word: {
            size_t s, e;
            editmath::wordAt(text_, cursor_, s, e);
            startSelecting(s, e);
            break;
        }
        case All: startSelecting(0, text_.size()); break;
        case PasteIt: paste(a); break;
        case Undo: undo(a, false); break;
        case Redo: undo(a, true); break;
        }
    }));
}

void TextEditScene::copySelection(App& app, bool cut)
{
    if (selStart() == selEnd()) { sound::play(Sfx::Error); return; }
    // From a private field (a password, a 2FA secret) the copy is a secret:
    // it goes after 60 seconds.
    const bool secret = privacy_ != Normal;
    clipboard::set(text_.substr(selStart(), selEnd() - selStart()), secret);
    if (cut) deleteSelection();
    else cursor_ = selEnd();
    selecting_ = false;
    sound::play(Sfx::Success);
    if (secret) app.toast(cut ? "Cut. It's cleared from the clipboard in 60 s" : "Copied. It's cleared from the clipboard in 60 s");
    else app.toast(cut ? "Cut" : "Copied");
}

void TextEditScene::deleteSelection()
{
    const size_t s = selStart(), e = selEnd();
    if (s == e) return;
    undo_.before(text_, cursor_, editmath::UndoHistory::Other, clock_);
    text_.erase(s, e - s);
    cursor_ = anchor_ = s;
    goalX_ = -1;
}

void TextEditScene::paste(App& app)
{
    if (clipboard::empty()) { sound::play(Sfx::Error); return; }
    const size_t len = utf8::length(text_);
    const size_t selLen = selecting_ ? utf8::length(text_.substr(selStart(), selEnd() - selStart())) : 0;
    const size_t room = maxChars_ > len - selLen ? maxChars_ - (len - selLen) : 0;
    const SecureString clean = editmath::cleanPaste(clipboard::text(), mode_ == MultiLine, room);
    if (clean.empty()) {
        sound::play(Sfx::Error);
        app.toast("No room to paste");
        return;
    }
    if (selecting_) deleteSelection();
    selecting_ = false;
    undo_.before(text_, cursor_, editmath::UndoHistory::Other, clock_);
    text_.insert(cursor_, clean);
    cursor_ += clean.size();
    goalX_ = -1;
    blink_ = 0;
    undo_.breakStep();
    if (clipboard::isSecret()) pastedSecret_ = true;
    sound::play(Sfx::Tap);
    if (utf8::length(clean) < utf8::length(clipboard::text())) app.toast("Pasted the part that fits");
    updateAutoCaps();
}

void TextEditScene::undo(App& app, bool redo)
{
    std::vector<TextEvent> pending;
    im_->flush(pending);   // ink still on the pad becomes text first
    for (const TextEvent& e : pending) apply(app, e);
    if (closed_) return;
    selecting_ = false;
    if (redo ? undo_.redo(text_, cursor_) : undo_.undo(text_, cursor_)) sound::play(Sfx::Toggle);
    else sound::play(Sfx::Error);
    goalX_ = -1;
    blink_ = 0;
    updateAutoCaps();
}

void TextEditScene::checkShake(App& app, float dt)
{
    if (!accel_) return;
    accelVector a{};
    hidAccelRead(&a);
    if (!a.x && !a.y && !a.z) return;   // no reading (yet)
    const bool shook = shake_.feed(a.x / level::kRawPerG, a.y / level::kRawPerG, a.z / level::kRawPerG, dt);
    if (!shook || !settings().shakeToUndo || selecting_) return;
    std::vector<TextEvent> pending;
    im_->flush(pending);
    for (const TextEvent& e : pending) apply(app, e);
    if (closed_ || !undo_.canUndo()) return;
    sound::play(Sfx::Open);
    app.push(std::make_unique<DialogScene>("Undo typing?", "Shaking the console takes back what you typed last.",
                                           "Undo", "Cancel", [this](App& a2, bool ok) {
                                               if (ok) undo(a2, false);
                                               shake_.reset();   // the dialog's time doesn't count
                                           }));
}

void TextEditScene::updateSelecting(App& app, const Input& in)
{
    const size_t before = cursor_;
    // D-Pad moves the selection's end (L: by word).
    const bool byWord = in.held & KEY_L;
    if (in.repeated(KEY_DLEFT)) cursor_ = byWord ? editmath::prevWordStart(text_, cursor_) : utf8::prev(text_, cursor_);
    if (in.repeated(KEY_DRIGHT)) cursor_ = byWord ? editmath::nextWordEnd(text_, cursor_) : utf8::next(text_, cursor_);
    if (in.repeated(KEY_DLEFT | KEY_DRIGHT)) goalX_ = -1;
    if (in.repeated(KEY_DUP)) moveVertical(app.gfx(), -1);
    if (in.repeated(KEY_DDOWN)) moveVertical(app.gfx(), 1);

    // Dragging on the panel works like a touchpad.
    if (in.touching && in.startedIn(kPadX, kPadY, kPadW, kPadH)) {
        if (in.touchDown) { lastX_ = in.x; lastY_ = in.y; dragX_ = dragY_ = 0; }
        dragX_ += in.x - lastX_;
        dragY_ += in.y - lastY_;
        lastX_ = in.x;
        lastY_ = in.y;
        while (dragX_ >= kCharStep) { cursor_ = utf8::next(text_, cursor_); dragX_ -= kCharStep; goalX_ = -1; }
        while (dragX_ <= -kCharStep) { cursor_ = utf8::prev(text_, cursor_); dragX_ += kCharStep; goalX_ = -1; }
        while (dragY_ >= kLineStep) { moveVertical(app.gfx(), 1); dragY_ -= kLineStep; }
        while (dragY_ <= -kLineStep) { moveVertical(app.gfx(), -1); dragY_ += kLineStep; }
    }
    if (cursor_ != before) blink_ = 0;

    selHeld_ = -1;
    int tapped = -1;
    for (int b = 0; b < kSelBtns; b++) {
        float x, y, w, h;
        selRect(b, x, y, w, h);
        if (in.holdingIn(x, y, w, h)) selHeld_ = b;
        if (in.tappedIn(x, y, w, h)) tapped = b;
    }
    if (in.pressed(KEY_Y)) tapped = Copy;
    if (in.pressed(KEY_X)) tapped = Cut;
    if (in.pressed(KEY_B) || in.tappedIn(kEditX, kBarY, kBtnW, kBarH)) tapped = Back;
    switch (tapped) {
    case WordLeft: cursor_ = editmath::prevWordStart(text_, cursor_); goalX_ = -1; sound::play(Sfx::Tap); break;
    case WordRight: cursor_ = editmath::nextWordEnd(text_, cursor_); goalX_ = -1; sound::play(Sfx::Tap); break;
    case SelWord: {
        size_t s, e;
        editmath::wordAt(text_, cursor_, s, e);
        anchor_ = s;
        cursor_ = e;
        sound::play(Sfx::Tap);
        break;
    }
    case SelAll: anchor_ = 0; cursor_ = text_.size(); sound::play(Sfx::Tap); break;
    case Cut: copySelection(app, true); break;
    case Copy: copySelection(app, false); break;
    case Paste: paste(app); break;
    case Delete:
        if (selStart() == selEnd()) { sound::play(Sfx::Error); break; }
        deleteSelection();
        selecting_ = false;
        sound::play(Sfx::Tap);
        break;
    case Back:
        selecting_ = false;
        sound::play(Sfx::Close);
        break;
    default: break;
    }
    if (!selecting_) updateAutoCaps();
}

void TextEditScene::update(App& app, const Input& raw, float dt)
{
    blink_ += dt;
    clock_ += dt;
    if (guard_ && !guard_(raw)) {
        finish(app, false);
        return;
    }
    checkShake(app, dt);

    // Button typing: A taps the highlighted key, suggestion or button, so
    // everything below sees it as a touch.
    nav_.setRects(focus::recorded());
    const Input in = nav_.filter(raw, true, kHighlightKeys);

    held_ = in.holdingIn(kCancelX, kBarY, kBtnW, kBarH) ? 0 : in.holdingIn(kDoneX, kBarY, kBtnW, kBarH) ? 1
          : (privacy_ != Secret && in.holdingIn(kSwitchX, kBarY, kBtnW, kBarH)) ? 2
          : in.holdingIn(kEditX, kBarY, kBtnW, kBarH) ? 3 : -1;

    if (selecting_) {
        if (in.pressed(KEY_START) || in.tappedIn(kDoneX, kBarY, kBtnW, kBarH)) { finish(app, true); return; }
        if (in.pressed(KEY_SELECT) || in.tappedIn(kCancelX, kBarY, kBtnW, kBarH)) { finish(app, false); return; }
        updateSelecting(app, in);
        return;
    }

    std::vector<TextEvent> events;
    im_->update(in, dt, events);

    // L + D-Pad starts selecting from the cursor.
    const u32 dpad = KEY_DLEFT | KEY_DRIGHT | KEY_DUP | KEY_DDOWN;
    if ((in.held & KEY_L) && in.pressed(dpad)) {
        im_->flush(events);
        for (const TextEvent& e : events) {
            apply(app, e);
            if (closed_) return;
        }
        startSelecting(cursor_, cursor_);
        updateSelecting(app, in);
        return;
    }
    if (in.tappedIn(kEditX, kBarY, kBtnW, kBarH)) {
        im_->flush(events);
        for (const TextEvent& e : events) {
            apply(app, e);
            if (closed_) return;
        }
        updateAutoCaps();
        openEditMenu(app);
        return;
    }

    // Physical buttons. Anything that moves on or closes first turns pending
    // input (handwriting ink) into text, so nothing is lost or misplaced.
    const bool done = in.pressed(KEY_START) || (in.pressed(KEY_A) && mode_ == SingleLine) ||
                      in.tappedIn(kDoneX, kBarY, kBtnW, kBarH);
    if (done || in.repeated(dpad) || in.pressed(KEY_Y | KEY_X)) im_->flush(events);
    if (in.repeated(KEY_DLEFT)) events.push_back({TextEvent::Left, ""});
    if (in.repeated(KEY_DRIGHT)) events.push_back({TextEvent::Right, ""});
    if (in.repeated(KEY_B) && !im_->undoPending()) events.push_back({TextEvent::Backspace, ""});
    if (in.pressed(KEY_Y)) events.push_back({TextEvent::Insert, " "});
    if (in.pressed(KEY_X)) events.push_back({TextEvent::Enter, ""});
    if (in.pressed(KEY_SELECT)) events.push_back({TextEvent::Cancel, ""});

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

    if (in.repeated(KEY_DUP)) { moveVertical(app.gfx(), -1); blink_ = 0; undo_.breakStep(); }
    if (in.repeated(KEY_DDOWN)) { moveVertical(app.gfx(), 1); blink_ = 0; undo_.breakStep(); }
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
    char count[40];
    if (selecting_)
        snprintf(count, sizeof count, "%u selected", (unsigned)utf8::length(text_.substr(selStart(), selEnd() - selStart())));
    else
        snprintf(count, sizeof count, "%u / %u", (unsigned)utf8::length(text_), (unsigned)maxChars_);
    g.text(count, 374, 30, 0.42f, selecting_ ? kAccentDeep : kInkSoft, Align::Right);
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
    if (selecting_ && selStart() < selEnd()) {   // the selection, behind the text
        const size_t a = selStart(), b = selEnd();
        for (int i = first; i < (int)lines.size() && i < first + visible; i++) {
            const auto& l = lines[i];
            const size_t next = i + 1 < (int)lines.size() ? lines[i + 1].start : text_.size() + 1;
            if (b <= l.start || a >= next) continue;
            const float x0 = g.measure(text_, l.start, std::max(a, l.start), kScale);
            float x1 = g.measure(text_, l.start, std::min(b, l.end), kScale);
            if (b > l.end) x1 += 5;   // runs on past the line's end (a newline or space)
            g.rect(kTextX + x0, kTextY + (i - first) * lh + 1, std::max(2.0f, x1 - x0), lh, fade(kAccent, 0.3f));
        }
    }
    for (int i = first; i < (int)lines.size() && i < first + visible; i++) {
        const auto& l = lines[i];
        const SecureString s(text_.data() + l.start, l.end - l.start);
        g.text(s.c_str(), kTextX, kTextY + (i - first) * lh, kScale, kInk);
    }

    // Cursor: solid while typing (or selecting), blinking when idle.
    if (selecting_ || fmodf(blink_, 1.0f) < 0.6f) {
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

void TextEditScene::drawSelectPanel(Gfx& g)
{
    // Strip: what's selected.
    const size_t n = utf8::length(text_.substr(selStart(), selEnd() - selStart()));
    char buf[48];
    if (n == 0) snprintf(buf, sizeof buf, "Selecting");
    else snprintf(buf, sizeof buf, "%u character%s", (unsigned)n, n == 1 ? "" : "s");
    g.textFit(buf, imbar::kStripX + imbar::kStripW * 0.5f, kBarY + (kBarH - g.lineHeight(0.45f)) * 0.5f, imbar::kStripW,
              0.45f, kInk, Align::Center);

    // The touchpad.
    g.roundRect(kPadX, kPadY + 1.5f, kPadW, kPadH, 12, kShadow);
    g.roundRect(kPadX, kPadY, kPadW, kPadH, 12, ui(hex(0xFFFFFF, 0xB8)));
    const float cy = kPadY + kPadH * 0.5f;
    for (int i = -1; i <= 1; i += 2) {   // arrows either side
        const float ax = i < 0 ? kPadX + 22 : kPadX + kPadW - 22;
        g.tri(ax + i * 7, cy, ax - i * 3, cy - 8, ax - i * 3, cy + 8, inkA(0x40));
    }
    g.text("Drag here to move the end", 160, cy - 26, 0.5f, kInk, Align::Center);
    g.text("of the selection", 160, cy - 8, 0.5f, kInk, Align::Center);
    g.text("or use the D-Pad (L + D-Pad: by word)", 160, cy + 16, 0.42f, kInkSoft, Align::Center);

    static const char* const kLabels[kSelBtns] = {"< Word", "Word >", "Word", "All", "Cut", "Copy", "Paste", "Delete",
                                                  "Back to typing"};
    for (int b = 0; b < kSelBtns; b++) {
        float x, y, w, h;
        selRect(b, x, y, w, h);
        const bool off = ((b == Cut || b == Copy || b == Delete) && selStart() == selEnd()) ||
                         (b == Paste && clipboard::empty());
        const u32 accent = b == Delete ? kDanger : b == Back ? kInkSoft : kAccentDeep;
        drawButton(g, x, y, w, h, kLabels[b], selHeld_ == b, off ? fade(accent, 0.4f) : accent);
    }
}

void TextEditScene::drawBottom(Gfx& g)
{
    g.rect(0, 0, Gfx::kBottomW, Gfx::kH, ui(hex(0xD5DEE7, 0xF4)));
    drawIconChip(g, kCancelX, kBarY, kBtnW, kBarH, IconId::Close, false, held_ == 0, kAccentDeep);
    // The switch shows the method it switches to.
    const bool toHand = (InputMethodId)(((int)savedMethod() + 1) % kInputMethodCount) == InputMethodId::Handwriting;
    if (privacy_ != Secret && !selecting_)
        drawIconChip(g, kSwitchX, kBarY, kBtnW, kBarH, toHand ? IconId::Pen : IconId::Keyboard, false, held_ == 2,
                     kAccentDeep);
    drawChip(g, kEditX, kBarY, kBtnW, kBarH, "Edit", selecting_, held_ == 3, kAccentDeep);
    drawIconChip(g, kDoneX, kBarY, kBtnW, kBarH, IconId::Check, true, held_ == 1, kAccentDeep);
    if (selecting_) drawSelectPanel(g);
    else im_->draw(g);
    nav_.draw(g);
}
