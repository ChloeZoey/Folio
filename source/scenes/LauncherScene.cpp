#include "scenes/LauncherScene.hpp"

#include <3ds.h>
#include <cmath>
#include <cstdio>
#include <memory>

#include "apps/AppRegistry.hpp"
#include "core/App.hpp"
#include "core/Clock.hpp"
#include "scenes/PlaceholderScene.hpp"
#include "ui/Gfx.hpp"
#include "ui/Segment.hpp"
#include "ui/Theme.hpp"
#include "ui/Widgets.hpp"

using namespace theme;

namespace {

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
    app.push(std::make_unique<PlaceholderScene>(apps::get(index)));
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
    if (in.pressed(KEY_Y)) app.toast("Find arrives in Phase 7");
    if (in.pressed(KEY_SELECT)) app.toast("Lock arrives in Phase 6");

    // Touch: highlight on press, open on a clean tap.
    if (in.touchDown) {
        int hit = cellAt(in.x, in.y);
        if (hit >= 0) selected_ = hit;
    }
    if (in.tap) {
        int hit = cellAt(in.x, in.y);
        if (hit >= 0 && hit == cellAt(in.startX, in.startY)) open(app, hit);
        if (in.tappedIn(kFindX, kDockY, kDockBtnW, kDockBtnH)) app.toast("Find arrives in Phase 7");
        if (in.tappedIn(kLockX, kDockY, kDockBtnW, kDockBtnH)) app.toast("Lock arrives in Phase 6");
    }

    pressedCell_ = in.touching ? cellAt(in.startX, in.startY) : -1;
    if (pressedCell_ >= 0 && cellAt(in.x, in.y) != pressedCell_) pressedCell_ = -1;
    findHeld_ = in.holdingIn(kFindX, kDockY, kDockBtnW, kDockBtnH);
    lockHeld_ = in.holdingIn(kLockX, kDockY, kDockBtnW, kDockBtnH);
}

void LauncherScene::drawTop(Gfx& g)
{
    const LocalTime now = rtc::now();

    // --- Big LCD clock (12-hour; a 24h option comes with Settings) ---------
    int h12 = now.hour % 12;
    if (h12 == 0) h12 = 12;
    char hhmm[8];
    snprintf(hhmm, sizeof hhmm, "%2d:%02d", h12, now.minute);
    char ss[4];
    snprintf(ss, sizeof ss, "%02d", now.second);

    SegmentStyle big;
    big.digitW = 38; big.digitH = 70; big.thickness = 9; big.spacing = 9;
    big.on = kInk; big.off = kInkGhost;
    SegmentStyle small;
    small.digitW = 15; small.digitH = 28; small.thickness = 4; small.spacing = 4;
    small.on = kAccentDeep; small.off = kInkGhost;

    const float sideW = segmentWidth(ss, small);
    const float total = segmentWidth(hhmm, big) + 12 + sideW;
    const float x0 = (Gfx::kTopW - total) * 0.5f;
    const float y0 = 34;
    const bool colon = now.millis < 500;

    g.setDepth(depth::kHero);
    const float bigW = segmentDraw(g, hhmm, x0, y0, big, colon);
    const float sx = x0 + bigW + 12;
    g.text(now.hour < 12 ? "AM" : "PM", sx + sideW * 0.5f, y0 + 4, 0.62f, kAccentDeep, Align::Center);
    segmentDraw(g, ss, sx, y0 + big.digitH - small.digitH, small);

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
            g.roundRect(cx + 6, cy + 3, kCellW - 12, kRowH - 6, 10, hex(0xFFFFFF, 0xE0));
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
    g.roundRect(4, kDockY - 4, Gfx::kBottomW - 8, kDockBtnH + 8, 14, hex(0xFFFFFF, 0x70));
    drawIconButton(g, kFindX, kDockY, kDockBtnW, kDockBtnH, IconId::Find, "Find", findHeld_, kAccentDeep);
    drawIconButton(g, kLockX, kDockY, kDockBtnW, kDockBtnH, IconId::Lock, "Lock", lockHeld_, kAccentDeep);
    g.text("START  Exit", Gfx::kBottomW * 0.5f, kDockY + 9, 0.4f, kInkSoft, Align::Center);
}
