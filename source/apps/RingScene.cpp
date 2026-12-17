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

void RingScene::update(App& app, const Input& in, float dt)
{
    t_ += dt;
    if (t_ > kAutoSilenceSec) sound::stopAlarm();
    else sound::updateAlarm();   // the gentle swell to full volume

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
    const u32 accent = ring_.kind == Ring::AlarmRing ? hex(0x2B72D2) : hex(0xF0761C);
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
    g.text(ring_.title.c_str(), 200, 130, 0.95f, kWhite, Align::Center);
    g.text(ring_.detail.c_str(), 200, 166, 0.6f, fade(kWhite, 0.85f), Align::Center);

    char now[16];
    rtc::formatTime(now, sizeof now, rtc::now(), settings().use24h);
    g.text(now, 200, 196, 0.55f, fade(kWhite, 0.7f), Align::Center);
}

void RingScene::drawBottom(Gfx& g)
{
    g.rectV(0, 0, Gfx::kBottomW, Gfx::kH, hex(0x1B2633), hex(0x0E151D));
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
