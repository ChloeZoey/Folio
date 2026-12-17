#include "apps/NightstandScene.hpp"

#include <3ds.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "apps/Services.hpp"
#include "core/App.hpp"
#include "core/Backlight.hpp"
#include "core/Clock.hpp"
#include "core/Settings.hpp"
#include "core/Sound.hpp"
#include "ui/BigClock.hpp"
#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"

using namespace theme;

namespace {
const u32 kGlow = hex(0xFF7A45);
constexpr u32 kFaceKeys = KEY_A | KEY_B | KEY_X | KEY_Y;
constexpr float kHoldToExit = 2.0f;
}

NightstandScene::NightstandScene()
{
    aptSetSleepAllowed(false);
}

NightstandScene::~NightstandScene()
{
    backlight::setBottom(true);
    aptSetSleepAllowed(true);
}

void NightstandScene::onResume(App&)
{
    graceSec_ = 0.6f;   // e.g. after an alarm was dismissed
}

void NightstandScene::update(App& app, const Input& in, float dt)
{
    t_ += dt;
    if (graceSec_ > 0) {
        graceSec_ -= dt;
        if (graceSec_ <= 0) backlight::setBottom(false);
        return;
    }
    // Only a face button held down counts; a button still held from before
    // (e.g. the one that opened nightstand) must be let go first.
    const bool holding = (in.held & kFaceKeys) != 0;
    if (!holding) armed_ = true;
    if (holding && armed_) {
        if (holdSec_ == 0) sound::play(Sfx::Tap);
        holdSec_ += dt;
        if (holdSec_ >= kHoldToExit) {
            backlight::setBottom(true);
            sound::play(Sfx::Close);
            app.pop();
        }
    } else {
        holdSec_ = 0;
    }
}

void NightstandScene::drawTop(Gfx& g)
{
    g.rect(0, 0, Gfx::kTopW, Gfx::kH, hex(0x05080C));

    // Drift slowly so nothing stays in one place all night.
    const float dx = sinf(t_ * 0.013f) * 30, dy = sinf(t_ * 0.017f) * 16;
    BigClockStyle st;
    st.size = 1.25f;
    st.on = fade(kGlow, 0.85f);
    st.off = hex(0xFF7A45, 0x10);
    st.accent = fade(kGlow, 0.6f);
    st.showSeconds = false;
    g.setDepth(depth::kContent);
    const LocalTime now = rtc::now();
    drawBigClock(g, 200 + dx, 52 + dy, now, st);

    char buf[64];
    rtc::formatLongDate(buf, sizeof buf, now);
    g.text(buf, 200 + dx, 154 + dy, 0.55f, fade(kGlow, 0.5f), Align::Center);

    if (holdSec_ > 0) {   // hold-to-exit progress, under the clock
        const float w = 160, x = 200 + dx - w * 0.5f, y = 216 + dy;   // below the alarm line
        g.roundRect(x, y, w, 4, 2, hex(0xFF7A45, 0x30));
        g.roundRect(x, y, w * std::min(1.0f, holdSec_ / kHoldToExit), 4, 2, fade(kGlow, 0.8f));
        g.text("Keep holding to exit", 200 + dx, y - 20, 0.45f, fade(kGlow, 0.6f), Align::Center);
    }

    s64 when = 0;
    if (const Alarm* a = services::nextAlarm((s64)rtc::nowMs(), &when)) {
        (void)a;
        char t[16];
        LocalTime lt = rtc::fromMs(when);
        rtc::formatTime(t, sizeof t, lt, settings().use24h);
        snprintf(buf, sizeof buf, "Alarm %s", t);
        g.text(buf, 200 + dx, 180 + dy, 0.5f, fade(kGlow, 0.45f), Align::Center);
    }
}

void NightstandScene::drawBottom(Gfx& g)
{
    g.rect(0, 0, Gfx::kBottomW, Gfx::kH, hex(0x05080C));
    g.text("Hold A, B, X or Y to exit", 160, 110, 0.5f, hex(0xFF7A45, 0x60), Align::Center);
}
