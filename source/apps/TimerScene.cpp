#include "apps/TimerScene.hpp"

#include <3ds.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "apps/Services.hpp"
#include "core/App.hpp"
#include "core/Clock.hpp"
#include "core/Sound.hpp"
#include "ui/Focus.hpp"
#include "ui/Gfx.hpp"
#include "ui/Segment.hpp"
#include "ui/Theme.hpp"
#include "ui/Widgets.hpp"

using namespace theme;

namespace {
const u32 kAccentTimer = hex(0xF0761C);
constexpr int kMaxTimers = 8;
const char* const kTabs[] = {"New", "Timers"};
constexpr float kTabX = 42, kTabY = 6, kTabW = 270, kTabH = 26;

struct Preset { const char* label; int seconds; const char* name; };
const Preset kPresets[] = {
    {"1 min", 60, "1 minute"}, {"3 min", 180, "Tea"}, {"5 min", 300, "5 minutes"},
    {"10 min", 600, "10 minutes"}, {"25 min", 1500, "Pomodoro"},
};
constexpr int kPresetCount = 5;
constexpr float kPresetY = 38, kPresetH = 24, kPresetW = 58, kPresetGap = 3.5f;

// Number pad: 3 columns x 4 rows; right column holds Start.
constexpr float kPadX = 8, kPadY = 68, kKeyW = 66, kKeyH = 40, kKeyGap = 3;
const char* const kKeys[12] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "00", "0", "Del"};
constexpr float kStartX = 216, kStartY = 68, kStartW = 96, kStartH = 4 * kKeyH + 3 * kKeyGap;

// Timers tab controls
constexpr float kListY = 38, kListH = 110;
constexpr float kCtlY = 156, kCtlH = 36;
constexpr float kPauseX = 8, kPauseW = 150;
constexpr float kPlusX = 164, kPlusW = 72;
constexpr float kResetX = 240, kResetW = 72;
constexpr float kDelX = 8, kDelY = 198, kDelW = 304, kDelH = 34;

enum Held { None = -1, Start = 100, Pause, Plus, Reset, Delete };

void keyRect(int i, float& x, float& y)
{
    x = kPadX + (i % 3) * (kKeyW + kKeyGap);
    y = kPadY + (i / 3) * (kKeyH + kKeyGap);
}

void drawRing(Gfx& g, float cx, float cy, float r, float thick, float progress, u32 color)
{
    g.ring(cx, cy, r - thick, r, inkA(0x18), 64);
    if (progress <= 0) return;
    // Arc from 12 o'clock, clockwise, as a pie of thin quads.
    const int seg = std::max(2, (int)(64 * progress));
    const float a0 = -1.5707963f, a1 = a0 + 6.2831853f * progress;
    for (int i = 0; i < seg; i++) {
        float t0 = a0 + (a1 - a0) * i / seg, t1 = a0 + (a1 - a0) * (i + 1) / seg;
        float c0 = cosf(t0), s0 = sinf(t0), c1 = cosf(t1), s1 = sinf(t1);
        g.tri(cx + c0 * r, cy + s0 * r, cx + c1 * r, cy + s1 * r, cx + c0 * (r - thick), cy + s0 * (r - thick), color);
        g.tri(cx + c0 * (r - thick), cy + s0 * (r - thick), cx + c1 * r, cy + s1 * r, cx + c1 * (r - thick), cy + s1 * (r - thick), color);
    }
    // Rounded end cap
    g.circle(cx + cosf(a1) * (r - thick * 0.5f), cy + sinf(a1) * (r - thick * 0.5f), thick * 0.5f, color);
    g.circle(cx + cosf(a0) * (r - thick * 0.5f), cy + sinf(a0) * (r - thick * 0.5f), thick * 0.5f, color);
}

// "1:05:00" -> seven-segment friendly text.
void segText(char* out, size_t n, long long ms)
{
    long long s = (ms + 999) / 1000;
    int h = (int)(s / 3600), m = (int)(s / 60 % 60), sec = (int)(s % 60);
    if (h > 0) snprintf(out, n, "%d:%02d:%02d", h, m, sec);
    else snprintf(out, n, "%02d:%02d", m, sec);
}
} // namespace

TimerScene::TimerScene()
{
    list_.setBounds(6, kListY, 308, kListH);
    list_.setRowHeight(36);
    list_.setCount((int)services::timers().size());
    if (!services::timers().empty()) tab_ = 1;
}

void TimerScene::onResume(App&)
{
    list_.setCount((int)services::timers().size());
}

long long TimerScene::entryMs() const
{
    std::string d = std::string(6 - std::min<size_t>(6, digits_.size()), '0') + digits_;
    int h = atoi(d.substr(0, 2).c_str()), m = atoi(d.substr(2, 2).c_str()), s = atoi(d.substr(4, 2).c_str());
    return ((long long)h * 3600 + m * 60 + s) * 1000;
}

void TimerScene::start(App& app, long long ms, const char* label)
{
    auto& timers = services::timers();
    if (ms <= 0) {
        sound::play(Sfx::Error);
        return;
    }
    if ((int)timers.size() >= kMaxTimers) {
        sound::play(Sfx::Error);
        app.toast("You can run up to 8 timers");
        return;
    }
    CountdownTimer t;
    t.id = services::newTimerId();
    char name[32];
    if (label) snprintf(name, sizeof name, "%s", label);
    else snprintf(name, sizeof name, "Timer %d", t.id);
    t.label = name;
    t.durationMs = ms;
    t.endMs = (s64)rtc::nowMs() + ms;
    t.running = true;
    timers.push_back(t);
    services::saveTimers();
    digits_.clear();
    sound::play(Sfx::Success);
    list_.setCount((int)timers.size());
    list_.setSelected((int)timers.size() - 1);
    tab_ = 1;
}

void TimerScene::update(App& app, const Input& in, float dt)
{
    const bool backTap = back_.update(in);
    t_ += dt;
    int hit = segmentedHit(in, kTabX, kTabY, kTabW, kTabH, 2);
    if (in.pressed(KEY_L)) hit = 0;
    if (in.pressed(KEY_R)) hit = 1;
    if (hit >= 0 && hit != tab_) {
        tab_ = hit;
        sound::play(Sfx::Toggle);
    }
    if ((in.pressed(KEY_B) || backTap)) {
        sound::play(Sfx::Close);
        app.pop();
        return;
    }
    if (tab_ == 0) updateNew(app, in);
    else updateTimers(app, in, dt);
}

void TimerScene::updateNew(App& app, const Input& in)
{
    held_ = None;
    for (int i = 0; i < 12; i++) {
        float x, y;
        keyRect(i, x, y);
        if (in.holdingIn(x, y, kKeyW, kKeyH)) held_ = i;
        if (!in.tappedIn(x, y, kKeyW, kKeyH)) continue;
        sound::play(Sfx::Tap);
        if (i == 11) {
            if (!digits_.empty()) digits_.pop_back();
        } else {
            std::string add = kKeys[i];
            for (char c : add)
                if (digits_.size() < 6 && !(digits_.empty() && c == '0')) digits_ += c;
        }
    }
    for (int i = 0; i < kPresetCount; i++) {
        float x = 8 + i * (kPresetW + kPresetGap);
        if (in.tappedIn(x, kPresetY, kPresetW, kPresetH)) {
            start(app, kPresets[i].seconds * 1000LL, kPresets[i].name);
            return;
        }
    }
    if (in.holdingIn(kStartX, kStartY, kStartW, kStartH)) held_ = Start;
    if (in.pressed(KEY_A) || in.tappedIn(kStartX, kStartY, kStartW, kStartH)) start(app, entryMs(), nullptr);
}

void TimerScene::updateTimers(App& app, const Input& in, float dt)
{
    auto& timers = services::timers();
    list_.update(in, dt, ListView::kBoth, false);
    if (in.pressed(KEY_X)) {
        tab_ = 0;
        return;
    }
    if (timers.empty()) return;
    const int sel = std::min(list_.selected(), (int)timers.size() - 1);
    CountdownTimer& t = timers[sel];
    const s64 now = (s64)rtc::nowMs();

    held_ = in.holdingIn(kPauseX, kCtlY, kPauseW, kCtlH) ? Pause
          : in.holdingIn(kPlusX, kCtlY, kPlusW, kCtlH) ? Plus
          : in.holdingIn(kResetX, kCtlY, kResetW, kCtlH) ? Reset
          : in.holdingIn(kDelX, kDelY, kDelW, kDelH) ? Delete : None;

    bool changed = false;
    if (in.pressed(KEY_A) || in.tappedIn(kPauseX, kCtlY, kPauseW, kCtlH)) {
        if (t.finished) {                      // restart a finished timer
            t.finished = false;
            t.running = true;
            t.endMs = now + t.durationMs;
        } else if (t.running) {
            t.remainingMs = t.remaining(now);
            t.running = false;
        } else {
            t.endMs = now + t.remainingMs;
            t.running = true;
        }
        sound::play(Sfx::Toggle);
        changed = true;
    } else if (in.tappedIn(kPlusX, kCtlY, kPlusW, kCtlH)) {
        const s64 minute = rtc::kMinuteMs;
        if (t.finished) {
            t.finished = false;
            t.running = true;
            t.endMs = now + minute;
            t.durationMs = minute;
        } else if (t.running) {
            t.endMs += minute;
            t.durationMs += minute;
        } else {
            t.remainingMs += minute;
            t.durationMs += minute;
        }
        sound::play(Sfx::Tap);
        changed = true;
    } else if (in.tappedIn(kResetX, kCtlY, kResetW, kCtlH)) {
        t.running = false;
        t.finished = false;
        t.remainingMs = t.durationMs;
        sound::play(Sfx::Tap);
        changed = true;
    } else if (in.pressed(KEY_Y) || in.tappedIn(kDelX, kDelY, kDelW, kDelH)) {
        timers.erase(timers.begin() + sel);
        list_.setCount((int)timers.size());
        sound::play(Sfx::Close);
        changed = true;
    }
    if (changed) services::saveTimers();
}

void TimerScene::drawTop(Gfx& g)
{
    const s64 now = (s64)rtc::nowMs();
    auto& timers = services::timers();
    const bool showTimer = tab_ == 1 && !timers.empty();
    const CountdownTimer* t = showTimer ? &timers[std::min(list_.selected(), (int)timers.size() - 1)] : nullptr;

    long long ms = t ? t->remaining(now) : entryMs();
    float progress = t ? t->progress(now) : (ms > 0 ? 1.0f : 0.0f);
    const bool blink = t && t->finished && fmodf(t_, 1.0f) < 0.5f;

    const float cx = 200, cy = 124, r = 92;
    g.setDepth(depth::kPanel);
    drawRing(g, cx, cy, r, 12, progress, t && !t->running && !t->finished ? hex(0x9AA6B2) : kAccentTimer);

    char text[32];
    segText(text, sizeof text, ms);
    SegmentStyle st;
    const bool longText = strlen(text) > 5;
    st.digitW = longText ? 20 : 26; st.digitH = longText ? 40 : 50;
    st.thickness = longText ? 5 : 6.5f; st.spacing = 5;
    st.on = blink ? kInkGhost : kInk; st.off = kInkGhost;
    g.setDepth(depth::kHero);
    segmentDraw(g, text, cx - segmentWidth(text, st) * 0.5f, cy - st.digitH * 0.5f - 6, st);

    g.setDepth(depth::kContent);
    const char* caption = t ? t->label.c_str() : (digits_.empty() ? "Enter a time" : "Ready");
    g.text(caption, cx, cy + 34, 0.5f, kInkSoft, Align::Center);
    if (t) {
        const char* state = t->finished ? "Done" : t->running ? "" : "Paused";
        if (*state) g.text(state, cx, cy - 64, 0.45f, kAccentTimer, Align::Center);
    }

    // Side summary of all timers
    if (!timers.empty()) {
        float y = 34;
        g.text("Timers", 312, y, 0.42f, kInkSoft);
        for (size_t i = 0; i < timers.size() && i < 8; i++) {
            y += 20;
            char buf[16];
            rtc::formatDuration(buf, sizeof buf, timers[i].remaining(now) + 999);
            const bool sel = t == &timers[i];
            g.text(buf, 312, y, 0.48f, sel ? kAccentTimer : (timers[i].running ? kInk : kInkSoft));
        }
    }
}

void TimerScene::drawNew(Gfx& g)
{
    for (int i = 0; i < kPresetCount; i++) {
        float x = 8 + i * (kPresetW + kPresetGap);
        drawChip(g, x, kPresetY, kPresetW, kPresetH, kPresets[i].label, false, false, kAccentTimer);
    }
    for (int i = 0; i < 12; i++) {
        float x, y;
        keyRect(i, x, y);
        focus::add(x, y, kKeyW, kKeyH);
        const bool held = held_ == i;
        g.roundRect(x, y + 1.5f, kKeyW, kKeyH, 10, kShadow);
        g.roundRectV(x, y + (held ? 1.5f : 0), kKeyW, kKeyH, 10,
                     held ? ui(hex(0xDCE6EF)) : ui(hex(0xFFFFFF, 0xF4)), held ? ui(hex(0xCAD7E3)) : ui(hex(0xEAF0F5, 0xF4)));
        g.text(kKeys[i], x + kKeyW * 0.5f, y + (held ? 1.5f : 0) + (kKeyH - g.lineHeight(0.7f)) * 0.5f, 0.7f,
               i == 11 ? kInkSoft : kInk, Align::Center);
    }
    drawButton(g, kStartX, kStartY, kStartW, kStartH, "Start", held_ == Start, kAccentTimer);
}

void TimerScene::drawTimers(Gfx& g)
{
    auto& timers = services::timers();
    if (timers.empty()) {
        drawEmptyState(g, 160, 110, "No timers running", "Tap New to start one");
        return;
    }
    const s64 now = (s64)rtc::nowMs();
    list_.draw(g, [&](Gfx& g, int i, float x, float y, float w, float h, bool sel) {
        const CountdownTimer& t = timers[i];
        g.roundRect(x + 2, y + 2, w - 10, h - 4, 9, sel ? ui(hex(0xFFFFFF, 0xF0)) : ui(hex(0xFFFFFF, 0x90)));
        if (sel) g.roundRect(x + 2, y + 2, 4, h - 4, 2, kAccentTimer);
        g.text(t.label.c_str(), x + 14, y + (h - g.lineHeight(0.5f)) * 0.5f, 0.5f, kInk);
        char buf[16];
        rtc::formatDuration(buf, sizeof buf, t.remaining(now) + 999);
        g.text(t.finished ? "Done" : buf, x + w - 18, y + (h - g.lineHeight(0.6f)) * 0.5f, 0.6f,
               t.running ? kAccentTimer : kInkSoft, Align::Right);
        // Thin progress bar along the bottom of the row
        g.rect(x + 12, y + h - 6, (w - 32) * t.progress(now), 2, fade(kAccentTimer, 0.6f));
    });

    const CountdownTimer& t = timers[std::min(list_.selected(), (int)timers.size() - 1)];
    const char* main = t.finished ? "Restart" : t.running ? "Pause" : "Resume";
    drawButton(g, kPauseX, kCtlY, kPauseW, kCtlH, main, held_ == Pause, kAccentTimer);
    drawChip(g, kPlusX, kCtlY, kPlusW, kCtlH, "+1 min", false, held_ == Plus, kAccentTimer);
    drawChip(g, kResetX, kCtlY, kResetW, kCtlH, "Reset", false, held_ == Reset, kAccentTimer);
    drawChip(g, kDelX, kDelY, kDelW, kDelH, "Delete timer", false, held_ == Delete, kDanger);
}

void TimerScene::drawBottom(Gfx& g)
{
    back_.draw(g);
    char second[24];
    snprintf(second, sizeof second, "Timers (%d)", (int)services::timers().size());
    const char* tabs[] = {kTabs[0], second};
    drawSegmented(g, kTabX, kTabY, kTabW, kTabH, tabs, 2, tab_, kAccentTimer);
    if (tab_ == 0) drawNew(g);
    else drawTimers(g);
}
