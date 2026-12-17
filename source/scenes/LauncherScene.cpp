#include "scenes/LauncherScene.hpp"

#include <3ds.h>
#include <cmath>
#include <cstdio>
#include <memory>

#include "apps/AppRegistry.hpp"
#include "apps/FindScene.hpp"
#include "apps/Services.hpp"
#include "core/App.hpp"
#include "core/Clock.hpp"
#include "core/Lock.hpp"
#include "core/Sound.hpp"
#include "ui/Gfx.hpp"
#include "ui/BigClock.hpp"
#include "ui/Theme.hpp"
#include "ui/Widgets.hpp"

using namespace theme;

namespace {

void lockOrExplain(App& app)
{
    if (lock::enabled()) {
        sound::play(Sfx::Close);
        app.lockNow();
    } else {
        app.toast("Set a PIN or pattern in Settings first");
    }
}

// Bottom-screen grid layout
constexpr int kCols = 4;
constexpr float kCellW = 80.0f;
constexpr float kRowH = 64.0f;
constexpr float kGridTop = 4.0f;
constexpr float kTile = 42.0f;

// Dock
constexpr float kDockY = 202.0f;
constexpr float kDockBtnW = 96.0f;
constexpr float kDockBtnH = 32.0f;
constexpr float kFindX = 8.0f;
constexpr float kLockX = Gfx::kBottomW - 8.0f - kDockBtnW;
constexpr float kExitX = 116.0f, kExitW = 88.0f;   // between Find and Lock

void cellOrigin(int i, float& x, float& y)
{
    x = (i % kCols) * kCellW;
    y = kGridTop + (i / kCols) * kRowH;
}

} // namespace

int LauncherScene::cellAt(int x, int y) const
{
    if (y < kGridTop || x < 0 || x >= kCols * kCellW) return -1;
    int col = (int)(x / kCellW);
    int row = (int)((y - kGridTop) / kRowH);
    int i = row * kCols + col;
    return (i >= 0 && i < apps::count()) ? i : -1;
}

void LauncherScene::open(App& app, int index)
{
    sound::play(Sfx::Open);
    app.push(apps::create(index));
}

void LauncherScene::update(App& app, const Input& in, float dt)
{
    t_ += dt;
    const int n = apps::count();

    // D-pad / Circle Pad navigation
    if (in.repeated(KEY_LEFT) && selected_ % kCols > 0) selected_--;
    if (in.repeated(KEY_RIGHT) && selected_ % kCols < kCols - 1 && selected_ + 1 < n) selected_++;
    if (in.repeated(KEY_UP) && selected_ - kCols >= 0) selected_ -= kCols;
    if (in.repeated(KEY_DOWN)) {
        if (selected_ + kCols < n) selected_ += kCols;
        else if (selected_ / kCols < (n - 1) / kCols) selected_ = n - 1;   // partial last row
    }

    if (in.pressed(KEY_A)) open(app, selected_);
    if (in.pressed(KEY_START)) app.quit();
    exitHeld_ = in.holdingIn(kExitX, kDockY + 3, kExitW, kDockBtnH - 6);
    if (in.pressed(KEY_Y)) { sound::play(Sfx::Open); app.push(std::make_unique<FindScene>()); }
    if (in.pressed(KEY_SELECT)) lockOrExplain(app);

    // Touch: highlight on press, open on a clean tap.
    if (in.touchDown) {
        int hit = cellAt(in.x, in.y);
        if (hit >= 0) selected_ = hit;
    }
    if (in.tap) {
        int hit = cellAt(in.x, in.y);
        if (hit >= 0 && hit == cellAt(in.startX, in.startY)) open(app, hit);
        if (in.tappedIn(kFindX, kDockY, kDockBtnW, kDockBtnH)) { sound::play(Sfx::Open); app.push(std::make_unique<FindScene>()); }
        if (in.tappedIn(kLockX, kDockY, kDockBtnW, kDockBtnH)) lockOrExplain(app);
        if (in.tappedIn(kExitX, kDockY + 3, kExitW, kDockBtnH - 6)) { app.quit(); return; }
    }

    pressedCell_ = in.touching ? cellAt(in.startX, in.startY) : -1;
    if (pressedCell_ >= 0 && cellAt(in.x, in.y) != pressedCell_) pressedCell_ = -1;
    findHeld_ = in.holdingIn(kFindX, kDockY, kDockBtnW, kDockBtnH);
    lockHeld_ = in.holdingIn(kLockX, kDockY, kDockBtnW, kDockBtnH);
}

void LauncherScene::drawTop(Gfx& g)
{
    const LocalTime now = rtc::now();

    // --- Big LCD clock ---------------------------------------------------
    BigClockStyle clockStyle;
    clockStyle.on = kInk;
    clockStyle.off = kInkGhost;
    clockStyle.accent = kAccentDeep;
    g.setDepth(depth::kHero);
    drawBigClock(g, Gfx::kTopW * 0.5f, 34, now, clockStyle);

    // --- Date -----------------------------------------------------------
    char date[48];
    rtc::formatLongDate(date, sizeof date, now);
    g.setDepth(depth::kContent);
    g.text(date, Gfx::kTopW * 0.5f, 114, 0.62f, kInkSoft, Align::Center);

    // --- Selected app card ----------------------------------------------
    const AppInfo& app = apps::get(selected_);
    g.setDepth(depth::kPanel);
    drawPanel(g, 14, 146, 372, 84);
    g.setDepth(depth::kContent);
    drawAppTile(g, app.icon, 26, 160, 54, app.colorTop, app.colorBottom);
    g.text(app.name, 94, 153, 0.75f, kInk);
    g.textWrapped(app.blurb, 94, 178, 0.48f, kInkSoft, 280);
    if (app.icon == IconId::Timer && services::pomodoroActive()) {   // the focus cycle at a glance
        const pomo::State& p = services::pomodoro();
        char status[48];
        pomo::formatStatus(status, sizeof status, p, (s64)rtc::nowMs());
        g.circle(100, 218, 4, hex(pomo::phaseRgb(p.phase)));
        g.text(status, 110, 210, 0.45f, p.running ? kInk : kInkSoft);
    }
    g.text(" Open", 376, 211, 0.45f, kInkSoft, Align::Right);
}

void LauncherScene::drawBottom(Gfx& g)
{
    const int n = apps::count();
    const float pulse = 0.5f + 0.5f * sinf(t_ * 4.0f);

    for (int i = 0; i < n; i++) {
        const AppInfo& app = apps::get(i);
        float cx, cy;
        cellOrigin(i, cx, cy);

        if (i == selected_) {
            g.roundRect(cx + 4, cy + 1, kCellW - 8, kRowH - 2, 12, fade(kAccent, 0.55f + 0.35f * pulse));
            g.roundRect(cx + 6, cy + 3, kCellW - 12, kRowH - 6, 10, ui(hex(0xFFFFFF, 0xE0)));
        }

        const bool pressed = (i == pressedCell_);
        const float size = pressed ? kTile * 0.9f : kTile;
        const float lift = (i == selected_ && !pressed) ? 1.5f * pulse : 0.0f;
        const float tx = cx + (kCellW - size) * 0.5f;
        const float ty = cy + 6 + (kTile - size) * 0.5f - lift;
        drawAppTile(g, app.icon, tx, ty, size, app.colorTop, app.colorBottom);

        g.text(app.name, cx + kCellW * 0.5f, cy + 50, 0.42f,
               i == selected_ ? kInk : kInkSoft, Align::Center);
    }

    // Dock
    g.roundRect(4, kDockY - 4, Gfx::kBottomW - 8, kDockBtnH + 8, 14, ui(hex(0xFFFFFF, 0x70)));
    drawIconButton(g, kFindX, kDockY, kDockBtnW, kDockBtnH, IconId::Find, "Find", findHeld_, kAccentDeep);
    drawIconButton(g, kLockX, kDockY, kDockBtnW, kDockBtnH, IconId::Lock, "Lock", lockHeld_, kAccentDeep);
    drawChip(g, kExitX, kDockY + 3, kExitW, kDockBtnH - 6, "Exit", false, exitHeld_, kAccentDeep);
}
