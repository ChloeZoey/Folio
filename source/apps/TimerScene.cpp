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

// Circle Pad dial (top screen, New tab). The pad reads about -156..156 on
// each axis; it engages past kDialEngage and lets go below kDialRelease.
constexpr float kTwoPi = 6.2831853f;
constexpr float kDialEngage = 48, kDialRelease = 32;
constexpr float kDialX = 124, kDialY = 130, kDialR = 98, kDialLabelR = 72;
const char* const kUnitNames[3] = {"hours", "minutes", "seconds"};
const char* const kUnitLetters[3] = {"h", "m", "s"};

int dialSteps(int unit) { return unit == 0 ? 12 : 60; }

// The value the pad points at: nearest step, with a little stickiness so it
// doesn't flicker between two values, and the labeled steps (every 5 minutes
// or seconds) a bit wider so round numbers are easy to hit.
int dialPick(float angle, int steps, int current)
{
    const float f = angle / kTwoPi * steps;
    auto dist = [steps](float a, float b) {
        const float d = fmodf(fabsf(a - b), (float)steps);
        return std::min(d, steps - d);
    };
    if (steps == 60) {
        const int m5 = (int)lroundf(f / 5) * 5 % 60;
        if (dist(f, (float)m5) < (current == m5 ? 0.95f : 0.75f)) return m5;
    }
    if (current >= 0 && current < steps && dist(f, (float)current) < 0.65f) return current;
    return (int)lroundf(f) % steps;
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

void TimerScene::entryUnits(int u[3]) const
{
    std::string d = std::string(6 - std::min<size_t>(6, digits_.size()), '0') + digits_;
    for (int i = 0; i < 3; i++) u[i] = atoi(d.substr(i * 2, 2).c_str());
}

void TimerScene::setEntryUnits(const int u[3])
{
    char buf[16];
    snprintf(buf, sizeof buf, "%02d%02d%02d", std::clamp(u[0], 0, 99), std::clamp(u[1], 0, 99), std::clamp(u[2], 0, 99));
    const char* p = buf;
    while (*p == '0') p++;   // digits_ never starts with 0
    digits_ = p;
}

long long TimerScene::entryMs() const
{
    int u[3];
    entryUnits(u);
    return ((long long)u[0] * 3600 + u[1] * 60 + u[2]) * 1000;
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
    dialUnit_ = 1;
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
        dialEngaged_ = false;
        dialWaitCenter_ = true;   // a pad still held from the other tab doesn't set anything
        sound::play(Sfx::Toggle);
    }
    if ((in.pressed(KEY_B) || backTap)) {
        sound::play(Sfx::Close);
        app.pop();
        return;
    }
    if (tab_ == 0) {
        updateDial(dt);
        updateNew(app, in);
    } else {
        updateTimers(app, in, dt);
    }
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
    if (in.pressed(KEY_Y) && !dialEngaged_) {   // pick the dial's unit by hand
        dialUnit_ = (dialUnit_ + 1) % 3;
        dialSwitch_ = 1;
        sound::play(Sfx::Toggle);
    }
    if (in.holdingIn(kStartX, kStartY, kStartW, kStartH)) held_ = Start;
    if (in.pressed(KEY_A) || in.tappedIn(kStartX, kStartY, kStartW, kStartH)) start(app, entryMs(), nullptr);
}

float TimerScene::dialTargetAngle() const
{
    int u[3];
    entryUnits(u);
    const int steps = dialSteps(dialUnit_);
    return (float)(u[dialUnit_] % steps) / steps * kTwoPi;
}

// The Circle Pad sets the active unit while pushed; letting it go back to the
// center commits it and moves on (hours -> minutes -> seconds -> hours). Only
// the D-pad drives the keypad highlight (focus::filter), so the pad is free here.
void TimerScene::updateDial(float dt)
{
    circlePosition cp;
    hidCircleRead(&cp);
    const float mag = hypotf((float)cp.dx, (float)cp.dy);
    if (dialWaitCenter_ && mag < kDialRelease) dialWaitCenter_ = false;
    const bool pushed = !dialWaitCenter_ && mag >= (dialEngaged_ ? kDialRelease : kDialEngage);
    if (pushed) {
        float a = atan2f((float)cp.dx, (float)cp.dy);   // clockwise from up; dy is positive up
        if (a < 0) a += kTwoPi;
        int u[3];
        entryUnits(u);
        const int steps = dialSteps(dialUnit_);
        const int v = dialPick(a, steps, u[dialUnit_] < steps ? u[dialUnit_] : -1);
        if (v != u[dialUnit_] || !dialEngaged_) {
            u[dialUnit_] = v;
            setEntryUnits(u);
            if (t_ - lastTick_ > 0.03f) {   // a tick per step, but not a buzz on fast sweeps
                sound::play(Sfx::Tap);
                lastTick_ = t_;
            }
        }
        dialEngaged_ = true;
    } else if (dialEngaged_) {
        dialEngaged_ = false;
        dialUnit_ = (dialUnit_ + 1) % 3;
        dialSwitch_ = 1;
        sound::play(Sfx::Toggle);
    }

    // The needle eases the shorter way round to the value.
    const float half = kTwoPi * 0.5f;
    const float d = fmodf(dialTargetAngle() - dialAngle_ + 2 * kTwoPi + half, kTwoPi) - half;
    dialAngle_ = fmodf(dialAngle_ + d * (1 - expf(-dt * 20)) + kTwoPi, kTwoPi);
    dialPush_ += ((dialEngaged_ ? 1.0f : 0.0f) - dialPush_) * (1 - expf(-dt * 14));
    dialSwitch_ = std::max(0.0f, dialSwitch_ - dt * 3);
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

void TimerScene::drawDial(Gfx& g)
{
    const int unit = dialUnit_, steps = dialSteps(unit);
    int u[3];
    entryUnits(u);

    // Face and tick marks
    g.setDepth(depth::kPanel);
    g.circle(kDialX, kDialY, kDialR, kPanel);
    g.ring(kDialX, kDialY, kDialR - 1.5f, kDialR, inkA(0x18), 64);
    for (int i = 0; i < steps; i++) {
        const bool major = steps == 12 || i % 5 == 0;
        const float a = i * kTwoPi / steps, sa = sinf(a), ca = cosf(a);
        const float r1 = kDialR - 6, r0 = r1 - (major ? 7 : 3.5f);
        g.line(kDialX + sa * r0, kDialY - ca * r0, kDialX + sa * r1, kDialY - ca * r1, major ? 2 : 1.2f,
               inkA(major ? 0x60 : 0x30));
    }

    // Numbers: they pop in a little when the unit changes.
    g.setDepth(depth::kContent);
    const float scale = 0.5f * (1 + 0.15f * dialSwitch_);
    const u32 numColor = fade(kInk, 1 - 0.6f * dialSwitch_);
    for (int i = 0; i < 12; i++) {
        const float a = i * kTwoPi / 12;
        char buf[4];
        if (unit == 0) snprintf(buf, sizeof buf, "%d", i);
        else snprintf(buf, sizeof buf, "%02d", i * 5);
        g.text(buf, kDialX + sinf(a) * kDialLabelR, kDialY - cosf(a) * kDialLabelR - g.lineHeight(scale) * 0.5f,
               scale, numColor, Align::Center);
    }

    // Needle with the value in a bubble at its tip, which swells while the pad is pushed.
    const float sa = sinf(dialAngle_), ca = cosf(dialAngle_);
    const float br = 15 + 2.5f * dialPush_;
    const float px = kDialX + sa * kDialLabelR, py = kDialY - ca * kDialLabelR;
    g.line(kDialX, kDialY, kDialX + sa * (kDialLabelR - br + 1), kDialY - ca * (kDialLabelR - br + 1), 2.5f, kAccentTimer);
    g.circle(kDialX, kDialY, 4.5f, kAccentTimer);
    g.setDepth(depth::kHero);
    if (dialPush_ > 0.01f) g.circle(px, py, br + 5 * dialPush_, fade(kAccentTimer, 0.25f * dialPush_));
    g.circle(px, py, br, kAccentTimer);
    char val[8];
    snprintf(val, sizeof val, unit == 0 ? "%d" : "%02d", u[unit]);   // as typed, even past the dial (e.g. 90 seconds)
    g.text(val, px, py - g.lineHeight(0.5f) * 0.5f, 0.5f, hex(0xFFFFFF), Align::Center);

    // Right side: the entry as h / m / s, the dial's unit highlighted.
    const float pcx = 318, boxW = 42, boxH = 52, gap = 8, by = 58;
    const float bx0 = pcx - (3 * boxW + 2 * gap) * 0.5f;
    char title[24];
    snprintf(title, sizeof title, "Set %s", kUnitNames[unit]);
    g.setDepth(depth::kContent);
    g.text(title, pcx, 30, 0.5f, kAccentTimer, Align::Center);
    SegmentStyle st;
    st.digitW = 13; st.digitH = 26; st.thickness = 3.5f; st.spacing = 3;
    st.off = kInkGhost;
    for (int k = 0; k < 3; k++) {
        const float bx = bx0 + k * (boxW + gap);
        const bool active = k == unit;
        g.setDepth(depth::kPanel);
        if (active) {
            g.roundRect(bx, by, boxW, boxH, 9, fade(kAccentTimer, 0.16f + 0.12f * dialPush_));
            g.roundRect(bx + 8, by + boxH - 4, boxW - 16, 3, 1.5f, kAccentTimer);
        } else {
            g.roundRect(bx, by, boxW, boxH, 9, inkA(0x0C));
        }
        if (k < 2) {
            g.circle(bx + boxW + gap * 0.5f, by + 16, 1.7f, inkA(0x60));
            g.circle(bx + boxW + gap * 0.5f, by + 28, 1.7f, inkA(0x60));
        }
        char buf[8];
        snprintf(buf, sizeof buf, "%02d", u[k]);
        st.on = active ? kAccentTimer : kInk;
        g.setDepth(depth::kHero);
        segmentDraw(g, buf, bx + (boxW - segmentWidth(buf, st)) * 0.5f, by + 7, st);
        g.setDepth(depth::kContent);
        g.text(kUnitLetters[k], bx + boxW * 0.5f, by + 35, 0.38f, active ? kAccentTimer : kInkSoft, Align::Center);
    }
    g.text(digits_.empty() ? "Enter a time" : "Ready: press Start", pcx, 122, 0.45f, kInkSoft, Align::Center);
    g.text("Circle Pad: point to set", pcx, 152, 0.4f, kInkSoft, Align::Center);
    g.text("Let go: next unit", pcx, 168, 0.4f, kInkSoft, Align::Center);
    g.text("Y: change unit", pcx, 184, 0.4f, kInkSoft, Align::Center);
    const int running = (int)services::timers().size();
    if (running > 0) {
        char buf[24];
        snprintf(buf, sizeof buf, running == 1 ? "1 timer running" : "%d timers running", running);
        g.text(buf, pcx, 212, 0.4f, kAccentTimer, Align::Center);
    }
}

void TimerScene::drawTop(Gfx& g)
{
    if (tab_ == 0) {
        drawDial(g);
        return;
    }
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
