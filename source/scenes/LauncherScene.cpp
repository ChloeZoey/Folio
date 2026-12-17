#include "scenes/LauncherScene.hpp"

#include <3ds.h>
#include <cmath>
#include <algorithm>
#include <cstdio>
#include <memory>

#include "apps/AppRegistry.hpp"
#include "apps/FindScene.hpp"
#include "apps/Services.hpp"
#include "core/App.hpp"
#include "core/Clock.hpp"
#include "core/DebugOpen.hpp"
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

// Bottom-screen grid layout: pages of 4 x 3 tiles, swiped sideways.
constexpr int kCols = 4;
constexpr int kRows = 3;
constexpr int kPerPage = kCols * kRows;
constexpr float kCellW = 80.0f;
constexpr float kRowH = 62.0f;
constexpr float kGridTop = 4.0f;
constexpr float kGridBottom = kGridTop + kRows * kRowH;
constexpr float kTile = 42.0f;
constexpr float kPageW = Gfx::kBottomW;
constexpr float kDotsY = 194.0f;      // page dots, between the grid and the dock
constexpr float kSwipeMin = 48.0f;    // a drag this far sideways turns the page

// Dock
constexpr float kDockY = 202.0f;
constexpr float kDockBtnW = 96.0f;
constexpr float kDockBtnH = 32.0f;
constexpr float kFindX = 8.0f;
constexpr float kLockX = Gfx::kBottomW - 8.0f - kDockBtnW;
constexpr float kExitX = 116.0f, kExitW = 88.0f;   // between Find and Lock

// Position of app i on its own page (add page * kPageW - scroll for screen x).
void cellOrigin(int i, float& x, float& y)
{
    const int slot = i % kPerPage;
    x = (i / kPerPage) * kPageW + (slot % kCols) * kCellW;
    y = kGridTop + (slot / kCols) * kRowH;
}

} // namespace

int LauncherScene::cellAt(int x, int y) const
{
    if (y < kGridTop || y >= kGridBottom || x < 0 || x >= kCols * kCellW) return -1;
    int col = (int)(x / kCellW);
    int row = (int)((y - kGridTop) / kRowH);
    int i = page_ * kPerPage + row * kCols + col;
    return (i >= 0 && i < apps::count()) ? i : -1;
}

int LauncherScene::pageCount() const
{
    return (apps::count() + kPerPage - 1) / kPerPage;
}

void LauncherScene::goToPage(int page, bool keepSlot)
{
    page = std::max(0, std::min(pageCount() - 1, page));
    if (page == page_) return;
    if (keepSlot) {
        const int slot = selected_ % kPerPage;
        selected_ = std::min(apps::count() - 1, page * kPerPage + slot);
    }
    page_ = page;
    sound::play(Sfx::Tap);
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
    if (!started_) {   // screenshots of the second page
        started_ = true;
        if (debugFlag("/page2") && pageCount() > 1) { page_ = 1; selected_ = kPerPage; scroll_ = kPageW; }
    }

    // D-pad / Circle Pad navigation. Left/right run across page edges.
    const int slot = selected_ % kPerPage;
    const int pageFirst = page_ * kPerPage;
    const int pageLast = std::min(n, pageFirst + kPerPage) - 1;
    if (in.repeated(KEY_LEFT)) {
        if (slot % kCols > 0) selected_--;
        else if (page_ > 0) {   // onto the previous page's last column, same row
            selected_ = (page_ - 1) * kPerPage + slot + kCols - 1;
            page_--;
            sound::play(Sfx::Tap);
        }
    }
    if (in.repeated(KEY_RIGHT)) {
        if (slot % kCols < kCols - 1 && selected_ + 1 <= pageLast) selected_++;
        else if (page_ + 1 < pageCount()) {   // onto the next page's first column
            const int next = (page_ + 1) * kPerPage;
            const int row = slot / kCols;
            selected_ = std::min(n - 1, next + row * kCols);
            page_++;
            sound::play(Sfx::Tap);
        }
    }
    if (in.repeated(KEY_UP) && slot - kCols >= 0) selected_ -= kCols;
    if (in.repeated(KEY_DOWN)) {
        if (selected_ + kCols <= pageLast) selected_ += kCols;
        else if (slot / kCols < (pageLast - pageFirst) / kCols) selected_ = pageLast;   // partial last row
    }
    if (in.pressed(KEY_L)) goToPage(page_ - 1, true);
    if (in.pressed(KEY_R)) goToPage(page_ + 1, true);

    // Swipe sideways on the grid to turn the page; the grid follows the stylus.
    if (in.touchDown) swiping_ = in.startY < kGridBottom + 10;
    const float dragX = (in.touching && swiping_) ? (float)(in.x - in.startX) : 0.0f;
    if (in.touchUp && swiping_) {
        const int dx = in.x - in.startX, dy = in.y - in.startY;
        if (std::abs(dx) >= kSwipeMin && std::abs(dx) > std::abs(dy)) goToPage(page_ + (dx < 0 ? 1 : -1), true);
        swiping_ = false;
    }
    // Tapping beside the page dots also turns the page.
    if (in.tap && pageCount() > 1 && in.startY >= kGridBottom && in.startY < kDockY - 4) {
        goToPage(page_ + (in.x >= kPageW * 0.5f ? 1 : -1), true);
    }

    // Ease toward the page (rubber-banded past the first/last page while dragging).
    float target = page_ * kPageW - dragX;
    const float maxScroll = (pageCount() - 1) * kPageW;
    if (target < 0) target *= 0.35f;
    if (target > maxScroll) target = maxScroll + (target - maxScroll) * 0.35f;
    if (in.touching && swiping_) scroll_ = target;
    else scroll_ += (target - scroll_) * std::min(1.0f, dt * 14.0f);
    if (std::fabs(target - scroll_) < 0.5f) scroll_ = target;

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
    // Keep the selection on the page shown (a swipe can move off it).
    if (selected_ / kPerPage != page_) selected_ = std::min(n - 1, page_ * kPerPage + selected_ % kPerPage);
    if (in.tap) {
        int hit = cellAt(in.x, in.y);
        if (hit >= 0 && hit == cellAt(in.startX, in.startY)) open(app, hit);
        if (in.tappedIn(kFindX, kDockY, kDockBtnW, kDockBtnH)) { sound::play(Sfx::Open); app.push(std::make_unique<FindScene>()); }
        if (in.tappedIn(kLockX, kDockY, kDockBtnW, kDockBtnH)) lockOrExplain(app);
        if (in.tappedIn(kExitX, kDockY + 3, kExitW, kDockBtnH - 6)) { app.quit(); return; }
    }

    pressedCell_ = (in.touching && !in.dragged) ? cellAt(in.startX, in.startY) : -1;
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
        cx = std::round(cx - scroll_);
        if (cx <= -kCellW || cx >= kPageW) continue;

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

    // Page dots
    const int pages = pageCount();
    if (pages > 1) {
        const float shown = scroll_ / kPageW;   // fractional page, for a sliding highlight
        const float gap = 12.0f, x0 = kPageW * 0.5f - gap * (pages - 1) * 0.5f;
        for (int p = 0; p < pages; p++) {
            const float near = std::max(0.0f, 1.0f - std::fabs(shown - p));
            g.circle(x0 + p * gap, kDotsY, 2.5f + 1.0f * near,
                     near > 0.5f ? kAccentDeep : fade(kInkSoft, 0.45f));
        }
    }

    // Dock
    g.roundRect(4, kDockY - 4, Gfx::kBottomW - 8, kDockBtnH + 8, 14, ui(hex(0xFFFFFF, 0x70)));
    drawIconButton(g, kFindX, kDockY, kDockBtnW, kDockBtnH, IconId::Find, "Find", findHeld_, kAccentDeep);
    drawIconButton(g, kLockX, kDockY, kDockBtnW, kDockBtnH, IconId::Lock, "Lock", lockHeld_, kAccentDeep);
    drawChip(g, kExitX, kDockY + 3, kExitW, kDockBtnH - 6, "Exit", false, exitHeld_, kAccentDeep);
}
