#include "apps/StopwatchScene.hpp"

#include <3ds.h>
#include <cstdio>

#include "apps/Services.hpp"
#include "core/App.hpp"
#include "core/Clock.hpp"
#include "core/Sound.hpp"
#include "ui/Gfx.hpp"
#include "ui/Segment.hpp"
#include "ui/Theme.hpp"
#include "ui/TopScroll.hpp"
#include "ui/Widgets.hpp"

using namespace theme;

namespace {
const u32 kAccentSw = hex(0x23A257);
constexpr float kLeftX = 8, kRightX = 164, kBtnY = 40, kBtnW = 148, kBtnH = 150;

// Split time of lap i (laps store the running total at each press).
s64 lapTime(const Stopwatch& sw, int i)
{
    return sw.laps[i] - (i > 0 ? sw.laps[i - 1] : 0);
}

void segTime(char* out, size_t n, s64 ms)
{
    s64 cs = ms / 10;
    int h = (int)(cs / 360000), m = (int)(cs / 6000 % 60), s = (int)(cs / 100 % 60), c = (int)(cs % 100);
    if (h > 0) snprintf(out, n, "%d:%02d:%02d", h, m, s);
    else snprintf(out, n, "%02d:%02d", m, s);
    (void)c;
}
} // namespace

StopwatchScene::StopwatchScene()
{
    laps_.setBounds(40, 136, 320, 92);   // inside the top screen's panel (130..234)
    laps_.setRowHeight(22);
    laps_.setDpadOnly(true);   // the D-pad steps through laps, the Circle Pad scrolls
    laps_.setCount((int)services::stopwatch().laps.size());
}

void StopwatchScene::startStop()
{
    Stopwatch& sw = services::stopwatch();
    const s64 now = (s64)rtc::nowMs();
    if (sw.running) {
        sw.accumulatedMs += now - sw.startMs;
        sw.running = false;
    } else {
        sw.startMs = now;
        sw.running = true;
    }
    sound::play(Sfx::Toggle);
    services::saveStopwatch();
}

void StopwatchScene::lapReset()
{
    Stopwatch& sw = services::stopwatch();
    if (sw.running) {
        sw.laps.push_back(sw.elapsed((s64)rtc::nowMs()));
        laps_.setCount((int)sw.laps.size());
        laps_.setSelected((int)sw.laps.size() - 1);
        sound::play(Sfx::Tap);
    } else {
        sw = Stopwatch{};
        laps_.setCount(0);
        sound::play(Sfx::Close);
    }
    services::saveStopwatch();
}

void StopwatchScene::update(App& app, const Input& in, float dt)
{
    const bool backTap = back_.update(in);
    laps_.update(in, dt, ListView::kDpad, false);
    laps_.scrollBy(TopScroll::stickSpeed() * dt);
    held_ = in.holdingIn(kLeftX, kBtnY, kBtnW, kBtnH) ? 0
          : in.holdingIn(kRightX, kBtnY, kBtnW, kBtnH) ? 1 : -1;

    if (in.pressed(KEY_A | KEY_R) || in.tappedIn(kRightX, kBtnY, kBtnW, kBtnH)) startStop();
    else if (in.pressed(KEY_X | KEY_L) || in.tappedIn(kLeftX, kBtnY, kBtnW, kBtnH)) lapReset();
    else if ((in.pressed(KEY_B) || backTap)) {
        sound::play(Sfx::Close);
        app.pop();
    }
}

void StopwatchScene::drawTop(Gfx& g)
{
    const Stopwatch& sw = services::stopwatch();
    const s64 elapsed = sw.elapsed((s64)rtc::nowMs());

    char main[24];
    segTime(main, sizeof main, elapsed);
    char cs[4];
    snprintf(cs, sizeof cs, "%02d", (int)(elapsed / 10 % 100));

    SegmentStyle big;
    big.digitW = 44; big.digitH = 80; big.thickness = 10; big.spacing = 10;
    big.on = kInk; big.off = kInkGhost;
    SegmentStyle small;
    small.digitW = 20; small.digitH = 38; small.thickness = 5; small.spacing = 5;
    small.on = kAccentSw; small.off = kInkGhost;

    const float w = segmentWidth(main, big) + 10 + segmentWidth(cs, small);
    const float x = (Gfx::kTopW - w) * 0.5f;
    g.setDepth(depth::kHero);
    const float mw = segmentDraw(g, main, x, 36, big);
    segmentDraw(g, cs, x + mw + 10, 36 + big.digitH - small.digitH, small);

    g.setDepth(depth::kPanel);
    drawPanel(g, 30, 130, 340, 104);
    g.setDepth(depth::kContent);
    if (sw.laps.empty()) {
        // The lap key's symbol (L; X works too), as in the prompts on the touch screen.
        g.text(sw.running ? "Press \uE004 to record a split" : elapsed ? "Paused" : "Ready", 200, 170, 0.5f, kInkSoft,
               Align::Center);
        return;
    }

    // Best / worst laps (only meaningful with 2+ laps).
    int best = 0, worst = 0;
    for (int i = 1; i < (int)sw.laps.size(); i++) {
        if (lapTime(sw, i) < lapTime(sw, best)) best = i;
        if (lapTime(sw, i) > lapTime(sw, worst)) worst = i;
    }
    const bool mark = sw.laps.size() >= 2;
    laps_.draw(g, [&](Gfx& g, int i, float x, float y, float w, float h, bool sel) {
        if (sel) g.roundRect(x, y + 1, w - 8, h - 2, 6, fade(kAccentSw, 0.15f));
        u32 color = kInk;
        const char* tag = "";
        if (mark && i == best) { color = kGood; tag = "Best"; }
        if (mark && i == worst) { color = kDanger; tag = "Worst"; }
        char buf[32];
        snprintf(buf, sizeof buf, "Lap %d", i + 1);
        g.text(buf, x + 10, y + 3, 0.45f, kInkSoft);
        g.text(tag, x + 80, y + 3, 0.4f, color);
        rtc::formatDuration(buf, sizeof buf, lapTime(sw, i), true);
        g.text(buf, x + 220, y + 2, 0.5f, color, Align::Right);
        rtc::formatDuration(buf, sizeof buf, sw.laps[i], true);
        g.text(buf, x + w - 16, y + 3, 0.45f, kInkSoft, Align::Right);
    });
}

void StopwatchScene::drawBottom(Gfx& g)
{
    back_.draw(g);
    const Stopwatch& sw = services::stopwatch();
    const bool stopped = !sw.running;
    const bool fresh = stopped && sw.elapsed(0) == 0 && sw.accumulatedMs == 0;

    // Lap / Reset is the secondary button: a slate grey (darker in dark mode),
    // faded toward the background while there's nothing to reset.
    const u32 neutral = g_dark ? hex(0x4A586A) : hex(0x5E6E86);
    drawButton(g, kLeftX, kBtnY, kBtnW, kBtnH, stopped ? "Reset" : "Lap", held_ == 0,
               fresh ? lerp(neutral, kBgBottom0, 0.45f) : neutral);
    drawButton(g, kRightX, kBtnY, kBtnW, kBtnH, stopped ? "Start" : "Stop", held_ == 1,
               stopped ? kAccentSw : kDanger);
    g.text(stopped ? " Reset" : " Lap", kLeftX + kBtnW * 0.5f, 206, 0.45f, kInkSoft, Align::Center);
    g.text(stopped ? " Start" : " Stop", kRightX + kBtnW * 0.5f, 206, 0.45f, kInkSoft, Align::Center);
}
