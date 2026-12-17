#include "apps/RingScene.hpp"

#include <3ds.h>
#include <cmath>
#include <cstdio>

#include "core/App.hpp"
#include "core/Backlight.hpp"
#include "core/Clock.hpp"
#include "core/Settings.hpp"
#include "core/Sound.hpp"
#include "ui/Gfx.hpp"
#include "ui/Icons.hpp"
#include "ui/Segment.hpp"
#include "ui/Theme.hpp"
#include "ui/Widgets.hpp"

using namespace theme;

namespace {
constexpr int kSnoozeMinutes = 9;
constexpr float kAutoSilenceSec = 5 * 60;
// A focus ring whose next phase started by itself: sound for a few seconds,
// then the alert closes on its own (leaving a toast) so work isn't blocked.
constexpr float kBriefSoundSec = 6, kBriefCloseSec = 10;
const u32 kFocusWork = hex(pomo::kWorkRgb), kFocusBreak = hex(pomo::kBreakRgb);
constexpr float kStopX = 20, kStopY = 40, kStopW = 280, kStopH = 96;
constexpr float kSnoozeX = 20, kSnoozeY = 150, kSnoozeW = 280, kSnoozeH = 52;
}

RingScene::RingScene(Ring ring) : ring_(std::move(ring))
{
    backlight::setBottom(true);
    sound::startAlarm(ring_.tone);
}

RingScene::~RingScene()
{
    sound::stopAlarm();
    services::setRingShowing(false);
}

void RingScene::dismiss(App& app, bool snooze)
{
    if (done_) return;
    done_ = true;
    sound::stopAlarm();
    if (snooze) {
        services::snooze(ring_.id, kSnoozeMinutes);
        char msg[40];
        snprintf(msg, sizeof msg, "Snoozing for %d minutes", kSnoozeMinutes);
        app.toast(msg);
    }
    app.pop();
}

void RingScene::startNextPhase(App& app)
{
    if (done_) return;
    services::pomodoro().start((s64)rtc::nowMs());
    services::savePomodoro();
    sound::play(Sfx::Toggle);
    dismiss(app, false);
}

void RingScene::update(App& app, const Input& in, float dt)
{
    t_ += dt;
    if (t_ > (briefRing() ? kBriefSoundSec : kAutoSilenceSec)) sound::stopAlarm();
    else sound::updateAlarm();   // the gentle swell to full volume

    if (ring_.kind == Ring::FocusRing) {
        held_ = in.holdingIn(kStopX, kStopY, kStopW, kStopH) ? 0
              : (!briefRing() && in.holdingIn(kSnoozeX, kSnoozeY, kSnoozeW, kSnoozeH)) ? 1 : -1;
        if (briefRing()) {
            if (t_ > kBriefCloseSec) {
                app.toast(ring_.title.c_str());
                dismiss(app, false);
            } else if (in.pressed(KEY_A | KEY_B) || in.tappedIn(kStopX, kStopY, kStopW, kStopH)) {
                dismiss(app, false);
            }
        } else if (in.pressed(KEY_A) || in.tappedIn(kStopX, kStopY, kStopW, kStopH)) {
            startNextPhase(app);
        } else if (in.pressed(KEY_B) || in.tappedIn(kSnoozeX, kSnoozeY, kSnoozeW, kSnoozeH)) {
            dismiss(app, false);   // "Later": the next phase waits on the Focus tab
        }
        return;
    }

    const bool canSnooze = ring_.kind == Ring::AlarmRing;
    held_ = in.holdingIn(kStopX, kStopY, kStopW, kStopH) ? 0
          : (canSnooze && in.holdingIn(kSnoozeX, kSnoozeY, kSnoozeW, kSnoozeH)) ? 1 : -1;

    if (in.pressed(KEY_A) || in.tappedIn(kStopX, kStopY, kStopW, kStopH)) dismiss(app, false);
    else if (canSnooze && (in.pressed(KEY_B | KEY_X | KEY_Y) || in.tappedIn(kSnoozeX, kSnoozeY, kSnoozeW, kSnoozeH)))
        dismiss(app, true);
}

void RingScene::drawTop(Gfx& g)
{
    const float pulse = 0.5f + 0.5f * sinf(t_ * 6.0f);
    const bool focusRing = ring_.kind == Ring::FocusRing;
    const u32 accent = ring_.kind == Ring::AlarmRing ? hex(0x2B72D2)
                     : focusRing ? (ring_.phase == pomo::Work ? kFocusWork : kFocusBreak) : hex(0xF0761C);
    g.rectV(0, 0, Gfx::kTopW, Gfx::kH, lerp(accent, kWhite, 0.35f + 0.15f * pulse), accent);

    // Expanding rings behind the icon, like ripples.
    for (int i = 0; i < 3; i++) {
        float p = fmodf(t_ * 0.6f + i / 3.0f, 1.0f);
        g.setDepth(depth::kBackground * 0.5f);
        g.ring(200, 82, 30 + p * 90, 32 + p * 90, fade(kWhite, (1 - p) * 0.5f), 48);
    }

    g.setDepth(depth::kHero);
    const float wob = sinf(t_ * 18.0f) * (pulse > 0.5f ? 3.0f : 0.0f);
    drawIcon(g, ring_.kind == Ring::AlarmRing ? IconId::Clock : IconId::Timer, 200 + wob, 82, 64,
             kWhite, accent);

    g.setDepth(depth::kContent);
    // Long titles ("Focus done — take a 5-minute break") shrink to fit.
    float scale = 0.95f;
    const float w = g.textWidth(ring_.title.c_str(), scale);
    if (w > 384) scale *= 384 / w;
    g.text(ring_.title.c_str(), 200, 130 + (0.95f - scale) * 18, scale, kWhite, Align::Center);
    g.text(ring_.detail.c_str(), 200, 166, 0.6f, fade(kWhite, 0.85f), Align::Center);

    if (focusRing) {
        char line[64];
        if (ring_.autoStarted) {
            const pomo::State& p = services::pomodoro();
            char left[16];
            rtc::formatDuration(left, sizeof left, p.remaining((s64)rtc::nowMs()) + 999);
            snprintf(line, sizeof line, "%s started: %s left", pomo::phaseName(p.phase), left);
        } else {
            snprintf(line, sizeof line, "%s is ready when you are", pomo::phaseName((pomo::Phase)ring_.phase));
        }
        g.text(line, 200, 196, 0.55f, fade(kWhite, 0.7f), Align::Center);
        return;
    }

    char now[16];
    rtc::formatTime(now, sizeof now, rtc::now(), settings().use24h);
    g.text(now, 200, 196, 0.55f, fade(kWhite, 0.7f), Align::Center);
}

void RingScene::drawBottom(Gfx& g)
{
    g.rectV(0, 0, Gfx::kBottomW, Gfx::kH, hex(0x1B2633), hex(0x0E151D));
    if (ring_.kind == Ring::FocusRing) {
        if (briefRing()) {
            drawButton(g, kStopX, kStopY, kStopW, kStopH, "OK", held_ == 0, hex(0x5E6E86));
            g.text(" OK", 160, 214, 0.45f, fade(kWhite, 0.6f), Align::Center);
        } else {
            const bool work = ring_.phase == pomo::Work;
            drawButton(g, kStopX, kStopY, kStopW, kStopH, work ? "Start focus" : "Start break", held_ == 0,
                       work ? kFocusWork : kFocusBreak);
            drawButton(g, kSnoozeX, kSnoozeY, kSnoozeW, kSnoozeH, "Later", held_ == 1, hex(0x5E6E86));
            g.text(" Start     Later", 160, 214, 0.45f, fade(kWhite, 0.6f), Align::Center);
        }
        return;
    }
    const bool canSnooze = ring_.kind == Ring::AlarmRing;
    drawButton(g, kStopX, kStopY, kStopW, kStopH, "Stop", held_ == 0, kDanger);
    if (canSnooze) {
        char label[24];
        snprintf(label, sizeof label, "Snooze %d min", kSnoozeMinutes);
        drawButton(g, kSnoozeX, kSnoozeY, kSnoozeW, kSnoozeH, label, held_ == 1, hex(0x5E6E86));
    }
    g.text(canSnooze ? " Stop    Snooze" : " Stop", 160, 214, 0.45f,
           fade(kWhite, 0.6f), Align::Center);
}
