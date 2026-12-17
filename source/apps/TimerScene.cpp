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
#include "core/DebugOpen.hpp"
#include "core/Settings.hpp"
#include "core/Sound.hpp"
#include "scenes/ActionSheetScene.hpp"
#include "scenes/DialogScene.hpp"
#include "ui/Focus.hpp"
#include "ui/Gfx.hpp"
#include "ui/Segment.hpp"
#include "ui/Theme.hpp"
#include "ui/Widgets.hpp"

using namespace theme;

namespace {
const u32 kAccentTimer = hex(0xF0761C);
constexpr int kMaxTimers = 8;
const char* const kTabs[] = {"New", "Timers", "Focus"};
constexpr int kTabCount = 3;
constexpr float kTabX = 42, kTabY = 6, kTabW = 270, kTabH = 26;

struct Preset { const char* label; int seconds; const char* name; };
const Preset kPresets[] = {
    {"1 min", 60, "1 minute"}, {"3 min", 180, "Tea"}, {"5 min", 300, "5 minutes"},
    {"10 min", 600, "10 minutes"}, {"25 min", 1500, "25 minutes"},   // Pomodoro cycles: the Focus tab
};
constexpr int kPresetCount = 5;
constexpr float kPresetY = 38, kPresetH = 24, kPresetW = 58, kPresetGap = 3.5f;

// Number pad: 3 columns x 4 rows; right column holds Start.
constexpr float kPadX = 8, kPadY = 68, kKeyW = 66, kKeyH = 40, kKeyGap = 3;
const char* const kKeys[12] = {"7", "8", "9", "4", "5", "6", "1", "2", "3", "00", "0", "Del"};   // same layout as the Calculator
constexpr float kStartX = 216, kStartY = 68, kStartW = 96, kStartH = 3 * kKeyH + 2 * kKeyGap;
// Circle Pad typing on/off (SELECT), beside the bottom row of keys.
constexpr float kStickX = kStartX, kStickY = kStartY + kStartH + kKeyGap, kStickW = kStartW, kStickH = kKeyH;

// Timers tab controls
constexpr float kListY = 38, kListH = 110;
constexpr float kCtlY = 156, kCtlH = 36;
constexpr float kPauseX = 8, kPauseW = 150;
constexpr float kPlusX = 164, kPlusW = 72;
constexpr float kResetX = 240, kResetW = 72;
constexpr float kDelX = 8, kDelY = 198, kDelW = 304, kDelH = 34;

enum Held { None = -1, Start = 100, Pause, Plus, Reset, Delete, FMain, FSkip, FReset, FAuto, FAdjust = 200 };

// Focus (Pomodoro) tab controls
constexpr float kFMainX = 8, kFMainY = 40, kFMainW = 196, kFMainH = 60;
constexpr float kFSideX = 210, kFSideW = 102, kFSideH = 28;
constexpr float kFSkipY = 40, kFResetY = 72;
constexpr float kFCellW = 148, kFCellH = 38, kFStepW = 38;   // settings: 2 x 2 cells of [-] value [+]
const float kFCellX[2] = {8, 164}, kFCellY[2] = {108, 152};
constexpr float kFAutoX = 8, kFAutoY = 198, kFAutoW = 304, kFAutoH = 34;
constexpr float kResetConfirmSec = 2.5f;
const char* const kFieldNames[pomo::FieldCount] = {"Focus", "Short break", "Long break", "Long break after"};

u32 phaseColor(int phase) { return hex(pomo::phaseRgb(phase)); }

void fieldRect(int f, float& x, float& y)
{
    x = kFCellX[f % 2];
    y = kFCellY[f / 2];
}

void fieldValue(char* out, size_t n, const pomo::Config& c, int f)
{
    if (f == pomo::FSessions) snprintf(out, n, "%d session%s", c.sessions, c.sessions == 1 ? "" : "s");
    else snprintf(out, n, "%d min", f == pomo::FWork ? c.workMin : f == pomo::FShort ? c.shortMin : c.longMin);
}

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
// The value only follows the pad while it's pushed well out: on release it
// springs back through the middle, which mustn't pick a new number.
constexpr float kDialSet = 90;
// A change in the last moments before letting go is the spring-back too: undo it.
constexpr float kDialSettle = 0.09f;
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
    if (debugFlag("/stick")) stick_.setOn(true);   // screenshots
    list_.setRowHeight(36);
    list_.setSelectFirst(true);   // tap selects (top screen shows it), double tap / hold / Y: its menu
    list_.setCount((int)services::timers().size());
    // Open where something is happening: a focus phase under way, else running timers.
    if (services::pomodoro().running || debugFlag("/focus")) tab_ = 2;
    else if (!services::timers().empty()) tab_ = 1;
    else if (services::pomodoroActive()) tab_ = 2;
    if (debugFlag("/stick") || debugFlag("/new")) tab_ = 0;   // screenshots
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

void TimerScene::update(App& app, const Input& input, float dt)
{
    // Circle Pad typing on the New tab, as in the Calculator: SELECT or the
    // Stick button. The stick points at a digit on a 7-8-9-on-top pad (5 at
    // rest); A types it, X 0, L 00, Y deletes, R starts, B turns it off.
    Input in = input;
    if (tab_ == 0) {
        stickHeld_ = in.holdingIn(kStickX, kStickY, kStickW, kStickH);
        if (in.pressed(KEY_SELECT) || in.tappedIn(kStickX, kStickY, kStickW, kStickH)) {
            stick_.toggle();
            sound::play(Sfx::Toggle);
            app.toast(stick_.on() ? " typing: point at a digit, press " : " typing off");
        }
    } else if (stick_.on()) {
        stick_.setOn(false);
    }
    if (stick_.on()) {
        const int digit = stick_.update();
        StickPad::mask(in);
        auto keyOf = [](const char* label) {
            for (int i = 0; i < 12; i++) if (!strcmp(kKeys[i], label)) return i;
            return -1;
        };
        const char d[2] = {(char)('0' + digit), 0};
        if (in.pressed(KEY_A)) typeKey(keyOf(d));
        if (in.pressed(KEY_X)) typeKey(keyOf("0"));
        if (in.pressed(KEY_L)) typeKey(keyOf("00"));
        if (in.repeated(KEY_Y)) typeKey(11);
        if (in.pressed(KEY_R)) { start(app, entryMs(), nullptr); return; }
        if (in.pressed(KEY_B)) { stick_.setOn(false); sound::play(Sfx::Toggle); }
        const u32 used = KEY_A | KEY_X | KEY_Y | KEY_L | KEY_R | KEY_B;
        in.down &= ~used;
        in.held &= ~used;
        in.repeat &= ~used;
        dialWaitCenter_ = true;   // the dial ignores the stick until it's back at rest
    }
    const bool backTap = back_.update(in);
    t_ += dt;
    int hit = segmentedHit(in, kTabX, kTabY, kTabW, kTabH, kTabCount);
    if (in.pressed(KEY_L)) hit = (tab_ + kTabCount - 1) % kTabCount;
    if (in.pressed(KEY_R)) hit = (tab_ + 1) % kTabCount;
    if (hit >= 0 && hit != tab_) switchTab(hit);
    if ((in.pressed(KEY_B) || backTap)) {
        sound::play(Sfx::Close);
        app.pop();
        return;
    }
    if (tab_ == 0) {
        if (!stick_.on()) updateDial(dt);
        updateNew(app, in);
    } else if (tab_ == 1) {
        updateTimers(app, in, dt);
    } else {
        updateFocus(app, in, dt);
    }
}

// Focus tab. A: Start / Pause (with the D-pad highlight showing, A taps the
// highlighted control instead), X: skip to the next phase, Y twice: reset the
// cycle. The -/+ settings apply to a phase that hasn't started yet, otherwise
// from the next phase on.
void TimerScene::updateFocus(App& app, const Input& in, float dt)
{
    pomo::Config& cfg = services::pomodoroConfig();
    pomo::State& p = services::pomodoro();
    const s64 now = (s64)rtc::nowMs();
    resetArm_ = std::max(0.0f, resetArm_ - dt);

    held_ = in.holdingIn(kFMainX, kFMainY, kFMainW, kFMainH) ? FMain
          : in.holdingIn(kFSideX, kFSkipY, kFSideW, kFSideH) ? FSkip
          : in.holdingIn(kFSideX, kFResetY, kFSideW, kFSideH) ? FReset
          : in.holdingIn(kFAutoX, kFAutoY, kFAutoW, kFAutoH) ? FAuto : None;
    for (int f = 0; f < pomo::FieldCount; f++) {
        float x, y;
        fieldRect(f, x, y);
        if (in.holdingIn(x, y, kFStepW, kFCellH)) held_ = FAdjust + f * 2;
        if (in.holdingIn(x + kFCellW - kFStepW, y, kFStepW, kFCellH)) held_ = FAdjust + f * 2 + 1;
    }

    bool changed = false;
    if (in.pressed(KEY_A) || in.tappedIn(kFMainX, kFMainY, kFMainW, kFMainH)) {
        p.toggle(now);
        sound::play(p.running ? Sfx::Success : Sfx::Toggle);
        resetArm_ = 0;
        changed = true;
    } else if (in.pressed(KEY_X) || in.tappedIn(kFSideX, kFSkipY, kFSideW, kFSideH)) {
        const pomo::Transition t = p.skip(cfg, now);
        char msg[48];
        snprintf(msg, sizeof msg, "Skipped. Now: %s", pomo::phaseName(t.next));
        app.toast(msg);
        sound::play(Sfx::Tap);
        resetArm_ = 0;
        changed = true;
    } else if (in.pressed(KEY_Y) || in.tappedIn(kFSideX, kFResetY, kFSideW, kFSideH)) {
        if (p.pristine()) {
            sound::play(Sfx::Error);
        } else if (resetArm_ > 0) {   // second press confirms: losing a half-done session shouldn't be one slip
            p.reset(cfg);
            resetArm_ = 0;
            sound::play(Sfx::Close);
            app.toast("Focus cycle reset");
            changed = true;
        } else {
            resetArm_ = kResetConfirmSec;
            sound::play(Sfx::Tap);
            if (in.pressed(KEY_Y)) app.toast("Press  again to reset");
        }
    } else if (in.tappedIn(kFAutoX, kFAutoY, kFAutoW, kFAutoH)) {
        cfg.autoStart = !cfg.autoStart;
        sound::play(Sfx::Toggle);
        changed = true;
    } else {
        for (int f = 0; f < pomo::FieldCount; f++) {
            float x, y;
            fieldRect(f, x, y);
            const int dir = in.tappedIn(x, y, kFStepW, kFCellH) ? -1
                          : in.tappedIn(x + kFCellW - kFStepW, y, kFStepW, kFCellH) ? 1 : 0;
            if (!dir) continue;
            const int before = pomo::field(cfg, (pomo::Field)f);
            if (pomo::adjust(cfg, (pomo::Field)f, dir) == before) {
                sound::play(Sfx::Error);
            } else {
                p.applyConfig(cfg);
                sound::play(Sfx::Tap);
                changed = true;
            }
        }
    }
    if (changed) services::savePomodoro();
}

void TimerScene::typeKey(int i)
{
    sound::play(Sfx::Tap);
    if (i == 11) {
        if (!digits_.empty()) digits_.pop_back();
    } else {
        std::string add = kKeys[i];
        for (char c : add)
            if (digits_.size() < 6 && !(digits_.empty() && c == '0')) digits_ += c;
    }
}

void TimerScene::updateNew(App& app, const Input& in)
{
    held_ = None;
    for (int i = 0; i < 12; i++) {
        float x, y;
        keyRect(i, x, y);
        if (in.holdingIn(x, y, kKeyW, kKeyH)) held_ = i;
        if (in.tappedIn(x, y, kKeyW, kKeyH)) typeKey(i);
    }
    for (int i = 0; i < kPresetCount; i++) {
        float x = 8 + i * (kPresetW + kPresetGap);
        if (in.tappedIn(x, kPresetY, kPresetW, kPresetH)) {
            start(app, kPresets[i].seconds * 1000LL, kPresets[i].name);
            return;
        }
    }
    if (in.pressed(KEY_Y)) {   // next unit: hours -> minutes -> seconds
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
        if (!dialEngaged_) { dialKept_ = -1; dialChangedAt_ = -1; }
        if (mag >= kDialSet) {
            float a = atan2f((float)cp.dx, (float)cp.dy);   // clockwise from up; dy is positive up
            if (a < 0) a += kTwoPi;
            int u[3];
            entryUnits(u);
            const int steps = dialSteps(dialUnit_);
            const int v = dialPick(a, steps, u[dialUnit_] < steps ? u[dialUnit_] : -1);
            if (v != u[dialUnit_]) {
                // Remember what it was, in case this turns out to be the spring-back.
                if (t_ - dialChangedAt_ > kDialSettle) dialKept_ = u[dialUnit_];
                dialChangedAt_ = t_;
                u[dialUnit_] = v;
                setEntryUnits(u);
                if (t_ - lastTick_ > 0.03f) {   // a tick per step, but not a buzz on fast sweeps
                    sound::play(Sfx::Tap);
                    lastTick_ = t_;
                }
            }
        }
        dialEngaged_ = true;
    } else if (dialEngaged_) {
        // Let go: keep the value (Y moves to the next unit), unless it only
        // just changed, which was the pad springing back.
        dialEngaged_ = false;
        if (dialKept_ >= 0 && t_ - dialChangedAt_ <= kDialSettle) {
            int u[3];
            entryUnits(u);
            u[dialUnit_] = dialKept_;
            setEntryUnits(u);
        }
    }

    // The needle eases the shorter way round to the value.
    const float half = kTwoPi * 0.5f;
    const float d = fmodf(dialTargetAngle() - dialAngle_ + 2 * kTwoPi + half, kTwoPi) - half;
    dialAngle_ = fmodf(dialAngle_ + d * (1 - expf(-dt * 20)) + kTwoPi, kTwoPi);
    dialPush_ += ((dialEngaged_ ? 1.0f : 0.0f) - dialPush_) * (1 - expf(-dt * 14));
    dialSwitch_ = std::max(0.0f, dialSwitch_ - dt * 3);
}

void TimerScene::switchTab(int tab)
{
    tab_ = tab;
    resetArm_ = 0;
    dialEngaged_ = false;
    dialWaitCenter_ = true;   // a pad still held from the other tab doesn't set anything
    sound::play(Sfx::Toggle);
}

// Pause / resume / restart, +1 min or reset on one timer; saves.
void TimerScene::timerAction(int id, TimerAction act)
{
    auto& timers = services::timers();
    auto it = std::find_if(timers.begin(), timers.end(), [id](const CountdownTimer& x) { return x.id == id; });
    if (it == timers.end()) return;
    CountdownTimer& t = *it;
    const s64 now = (s64)rtc::nowMs();
    if (act == TimerAction::Toggle) {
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
    } else if (act == TimerAction::PlusMinute) {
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
    } else {
        t.running = false;
        t.finished = false;
        t.remainingMs = t.durationMs;
        sound::play(Sfx::Tap);
    }
    services::saveTimers();
}

void TimerScene::confirmDelete(App& app, int id)
{
    const auto& timers = services::timers();
    auto it = std::find_if(timers.begin(), timers.end(), [id](const CountdownTimer& x) { return x.id == id; });
    if (it == timers.end()) return;
    sound::play(Sfx::Open);
    app.push(std::make_unique<DialogScene>("Delete timer?", "\"" + it->label + "\" will be removed.",
        "Delete", "Cancel", [this, id](App&, bool ok) {
            if (!ok) return;
            auto& v = services::timers();
            v.erase(std::remove_if(v.begin(), v.end(), [id](const CountdownTimer& x) { return x.id == id; }), v.end());
            services::saveTimers();
            list_.setCount((int)v.size());
        }, true));
}

// The selected timer's menu (Y, long press or double tap): everything the
// buttons below the list do, for the buttons.
void TimerScene::timerMenu(App& app, int index)
{
    const auto& timers = services::timers();
    if (index < 0 || index >= (int)timers.size()) return;
    const CountdownTimer& t = timers[index];
    const int id = t.id;
    sound::play(Sfx::Open);
    app.push(std::make_unique<ActionSheetScene>(t.label,
        std::vector<std::string>{t.finished ? "Restart" : t.running ? "Pause" : "Resume", "+1 min", "Reset",
                                 "!Delete"},
        [this, id](App& a, int choice) {
            if (choice == 0) timerAction(id, TimerAction::Toggle);
            else if (choice == 1) timerAction(id, TimerAction::PlusMinute);
            else if (choice == 2) timerAction(id, TimerAction::Reset);
            else if (choice == 3) confirmDelete(a, id);
        }));
}

void TimerScene::updateTimers(App& app, const Input& in, float dt)
{
    auto& timers = services::timers();
    const int picked = list_.update(in, dt, ListView::kBoth, false);
    if (in.pressed(KEY_X)) {
        switchTab(0);
        return;
    }
    if (timers.empty()) return;
    const int sel = std::min(list_.selected(), (int)timers.size() - 1);
    const int id = timers[sel].id;

    held_ = in.holdingIn(kPauseX, kCtlY, kPauseW, kCtlH) ? Pause
          : in.holdingIn(kPlusX, kCtlY, kPlusW, kCtlH) ? Plus
          : in.holdingIn(kResetX, kCtlY, kResetW, kCtlH) ? Reset
          : in.holdingIn(kDelX, kDelY, kDelW, kDelH) ? Delete : None;

    if (picked >= 0 || list_.longPressed() >= 0 || in.pressed(KEY_Y)) timerMenu(app, sel);
    else if (in.pressed(KEY_A) || in.tappedIn(kPauseX, kCtlY, kPauseW, kCtlH)) timerAction(id, TimerAction::Toggle);
    else if (in.tappedIn(kPlusX, kCtlY, kPlusW, kCtlH)) timerAction(id, TimerAction::PlusMinute);
    else if (in.tappedIn(kResetX, kCtlY, kResetW, kCtlH)) timerAction(id, TimerAction::Reset);
    else if (in.tappedIn(kDelX, kDelY, kDelW, kDelH)) confirmDelete(app, id);
}

void TimerScene::drawDial(Gfx& g)
{
    const int unit = dialUnit_, steps = dialSteps(unit);
    int u[3];
    entryUnits(u);

    {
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
    }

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
    if (!stick_.on()) g.text(digits_.empty() ? "Enter a time" : "Ready: press Start", pcx, 122, 0.45f, kInkSoft, Align::Center);
    // Button prompts (system-font button symbols), two columns.
    const float c1 = pcx - 70, c2 = pcx + 6;
    if (stick_.on()) {
        const char* kTyping = "Typing digits";   // led by the Circle Pad symbol
        const float tw = g.textWidth("\uE077", 0.4f * 1.3f) + 4 + g.textWidth(kTyping, 0.4f);
        drawPrompt(g, pcx - tw * 0.5f, 134, "\uE077", kTyping, kAccentTimer, 0.4f);
        drawPrompt(g, c1, 152, "\uE077", "Point", kInkSoft);
        drawPrompt(g, c2, 152, "\uE000", "Type", kInkSoft);
        drawPrompt(g, c1, 170, "\uE002", "0", kInkSoft);
        drawPrompt(g, c2, 170, "\uE004", "00", kInkSoft);
        drawPrompt(g, c1, 188, "\uE003", "Delete", kInkSoft);
        drawPrompt(g, c2, 188, "\uE005", "Start", kInkSoft);
        drawPrompt(g, c1, 206, "\uE001", "Dial", kInkSoft);
    } else {
        drawPrompt(g, c1, 144, "\uE077", "Set", kInkSoft);
        drawPrompt(g, c2, 144, "\uE003", "Next unit", kInkSoft);
        drawPrompt(g, c1, 163, "\uE000", "Start", kInkSoft);
        // SELECT has no symbol: a small key cap in its place, then the label as drawPrompt lays it out.
        const float s = 0.46f, ks = s * 0.72f, kw = g.textWidth("SELECT", ks) + 8, h = g.lineHeight(s);
        g.roundRect(c2, 163 + 1, kw, h - 2, 4, fade(kInkSoft, 0.18f));
        g.text("SELECT", c2 + 4, 163 + (h - g.lineHeight(ks)) * 0.5f, ks, kInkSoft);
        g.text("Type", c2 + kw + 4, 163, s, kInkSoft);
    }
    const int running = (int)services::timers().size();
    if (running > 0) {
        char buf[24];
        snprintf(buf, sizeof buf, running == 1 ? "1 timer running" : "%d timers running", running);
        g.text(buf, pcx, 224, 0.4f, kAccentTimer, Align::Center);
    }
}

void TimerScene::drawTop(Gfx& g)
{
    if (tab_ == 0) {
        drawDial(g);
        return;
    }
    if (tab_ == 2) {
        drawFocusTop(g);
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

    // Button prompts, bottom right.
    {
        struct P { const char* key; const char* label; };
        P ps[3];
        int n = 0;
        if (t) ps[n++] = {"", t->finished ? "Restart" : t->running ? "Pause" : "Resume"};
        if (t) ps[n++] = {"", "Menu"};
        ps[n++] = {"", "New"};
        constexpr float kScale = 0.4f, kGap = 12;
        float total = kGap * (n - 1);
        for (int i = 0; i < n; i++)
            total += g.textWidth(ps[i].key, kScale * 1.3f) + 4 + g.textWidth(ps[i].label, kScale);
        float x = 392 - total;
        for (int i = 0; i < n; i++) x += drawPrompt(g, x, 218, ps[i].key, ps[i].label, kInkSoft, kScale) + kGap;
    }

    // The focus cycle, if one is under way (it lives on the Focus tab).
    if (services::pomodoroActive()) {
        const pomo::State& p = services::pomodoro();
        char buf[48];
        pomo::formatStatus(buf, sizeof buf, p, now);
        g.circle(14, 224, 4, phaseColor(p.phase));
        g.text(buf, 24, 216, 0.45f, p.running ? kInk : kInkSoft);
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
        if (stick_.on() && kKeys[i][0] == '0' + stick_.digit() && kKeys[i][1] == 0)   // the digit the stick points at
            g.roundRect(x - 2, y - 2, kKeyW + 4, kKeyH + 4.5f, 12, kAccentTimer);
        g.roundRect(x, y + 1.5f, kKeyW, kKeyH, 10, kShadow);
        g.roundRectV(x, y + (held ? 1.5f : 0), kKeyW, kKeyH, 10,
                     held ? ui(hex(0xDCE6EF)) : ui(hex(0xFFFFFF, 0xF4)), held ? ui(hex(0xCAD7E3)) : ui(hex(0xEAF0F5, 0xF4)));
        g.text(kKeys[i], x + kKeyW * 0.5f, y + (held ? 1.5f : 0) + (kKeyH - g.lineHeight(0.7f)) * 0.5f, 0.7f,
               i == 11 ? kInkSoft : kInk, Align::Center);
    }
    drawButton(g, kStartX, kStartY, kStartW, kStartH, "Start", held_ == Start, kAccentTimer);
    drawChip(g, kStickX, kStickY, kStickW, kStickH, "Stick", stick_.on(), stickHeld_, kAccentTimer);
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
        g.textFit(t.label.c_str(), x + 14, y + (h - g.lineHeight(0.5f)) * 0.5f, w - 110, 0.5f, kInk);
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
    const char* tabs[] = {kTabs[0], second, kTabs[2]};
    drawSegmented(g, kTabX, kTabY, kTabW, kTabH, tabs, kTabCount, tab_, kAccentTimer);
    if (tab_ == 0) drawNew(g);
    else if (tab_ == 1) drawTimers(g);
    else drawFocus(g);
}

void TimerScene::drawFocusTop(Gfx& g)
{
    const pomo::Config& cfg = services::pomodoroConfig();
    const pomo::State& p = services::pomodoro();
    const pomo::DayStats& stats = services::pomodoroStats();
    const s64 now = (s64)rtc::nowMs();
    const u32 col = phaseColor(p.phase);
    const float cx = 200, cy = 122, r = 90;

    // Progress ring: the time left in this phase, in the phase colour.
    g.setDepth(depth::kPanel);
    if (p.running) g.circle(cx, cy, r - 16, fade(col, 0.07f + 0.03f * sinf(t_ * 2.5f)));
    drawRing(g, cx, cy, r, 14, 1 - p.progress(now), p.running ? col : fade(col, 0.5f));

    g.setDepth(depth::kContent);
    g.text(pomo::phaseName(p.phase), cx, cy - 62, 0.62f, col, Align::Center);

    char text[32];
    segText(text, sizeof text, p.remaining(now));
    SegmentStyle st;
    const bool longText = strlen(text) > 5;
    st.digitW = longText ? 20 : 26; st.digitH = longText ? 40 : 50;
    st.thickness = longText ? 5 : 6.5f; st.spacing = 5;
    st.on = p.running ? kInk : kInkSoft; st.off = kInkGhost;
    g.setDepth(depth::kHero);
    segmentDraw(g, text, cx - segmentWidth(text, st) * 0.5f, cy - st.digitH * 0.5f - 6, st);

    g.setDepth(depth::kContent);
    char line[40];
    if (p.running) {
        char at[16];
        rtc::formatTime(at, sizeof at, rtc::fromMs(p.endMs), settings().use24h);
        snprintf(line, sizeof line, "Ends at %s", at);
    } else {
        snprintf(line, sizeof line, "%s", p.phaseFresh() ? "Press Start" : "Paused");
    }
    g.text(line, cx, cy + 28, 0.45f, kInkSoft, Align::Center);

    // Session dots: filled for focus sessions done in this cycle, a ring for the current one.
    const int n = cfg.sessions;
    const float gap = 15, dotY = cy + 56, x0 = cx - (n - 1) * gap * 0.5f;
    const u32 work = phaseColor(pomo::Work);
    for (int k = 0; k < n; k++) {
        const float x = x0 + k * gap;
        if (k < p.done) g.circle(x, dotY, 5, work);
        else if (k == p.done && p.phase == pomo::Work) g.ring(x, dotY, 3.5f, 5.5f, work, 20);
        else g.ring(x, dotY, 3.5f, 5.5f, inkA(0x38), 20);
    }

    // Left: today's focus. Right: what comes next.
    const s64 today = rtc::dayStart(now);
    const int sessions = stats.sessionsOn(today);
    char num[16];
    g.text("Today", 54, 52, 0.45f, kInkSoft, Align::Center);
    snprintf(num, sizeof num, "%d", sessions);
    g.text(num, 54, 70, 1.1f, sessions ? work : kInkSoft, Align::Center);
    g.text(sessions == 1 ? "session" : "sessions", 54, 106, 0.42f, kInkSoft, Align::Center);
    snprintf(num, sizeof num, "%d min", stats.minutesOn(today));
    g.text(num, 54, 134, 0.6f, kInk, Align::Center);
    g.text("focused", 54, 156, 0.42f, kInkSoft, Align::Center);

    const pomo::Phase next = p.upcoming(cfg);
    g.text("Next", 346, 52, 0.45f, kInkSoft, Align::Center);
    g.text(pomo::phaseName(next), 346, 72, 0.5f, phaseColor(next), Align::Center);
    snprintf(num, sizeof num, "%d min", (int)(pomo::phaseMs(cfg, next) / rtc::kMinuteMs));
    g.text(num, 346, 92, 0.5f, kInk, Align::Center);
    g.text("Auto-start", 346, 134, 0.42f, kInkSoft, Align::Center);
    g.text(cfg.autoStart ? "On" : "Off", 346, 152, 0.5f, kInk, Align::Center);

    g.text(" Start/Pause    Skip    Reset    Tabs", cx, 220, 0.4f, kInkSoft, Align::Center);
}

void TimerScene::drawFocus(Gfx& g)
{
    const pomo::Config& cfg = services::pomodoroConfig();
    const pomo::State& p = services::pomodoro();
    const u32 col = phaseColor(p.phase);

    const char* main = p.running ? "Pause"
                     : !p.phaseFresh() ? "Resume"
                     : p.phase == pomo::Work ? "Start focus" : "Start break";
    drawButton(g, kFMainX, kFMainY, kFMainW, kFMainH, main, held_ == FMain, col);
    drawChip(g, kFSideX, kFSkipY, kFSideW, kFSideH, "Skip", false, held_ == FSkip, col);
    drawChip(g, kFSideX, kFResetY, kFSideW, kFSideH, resetArm_ > 0 ? "Reset?" : "Reset", resetArm_ > 0,
             held_ == FReset, kDanger);

    for (int f = 0; f < pomo::FieldCount; f++) {
        float x, y;
        fieldRect(f, x, y);
        drawChip(g, x, y, kFStepW, kFCellH, "−", false, held_ == FAdjust + f * 2, col);
        drawChip(g, x + kFCellW - kFStepW, y, kFStepW, kFCellH, "+", false,
                 held_ == FAdjust + f * 2 + 1, col);
        char val[24];
        fieldValue(val, sizeof val, cfg, f);
        const float mx = x + kFCellW * 0.5f;
        g.text(kFieldNames[f], mx, y + 2, 0.38f, kInkSoft, Align::Center);
        g.text(val, mx, y + 17, 0.5f, kInk, Align::Center);
    }

    // Auto-start row: the whole row toggles.
    focus::add(kFAutoX, kFAutoY, kFAutoW, kFAutoH);
    g.roundRect(kFAutoX, kFAutoY + 1, kFAutoW, kFAutoH, 10, kShadow);
    g.roundRect(kFAutoX, kFAutoY, kFAutoW, kFAutoH, 10, held_ == FAuto ? ui(hex(0xDCE6EF)) : ui(hex(0xFFFFFF, 0xE8)));
    g.text("Start the next phase by itself", kFAutoX + 12, kFAutoY + (kFAutoH - g.lineHeight(0.45f)) * 0.5f, 0.45f, kInk);
    drawToggle(g, kFAutoX + kFAutoW - 50, kFAutoY + (kFAutoH - 22) * 0.5f, cfg.autoStart, col, false);   // the row is the stop
}
