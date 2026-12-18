#include "scenes/LauncherScene.hpp"

#include <3ds.h>
#include <citro2d.h>
#include <cmath>
#include <algorithm>
#include <cstdio>
#include <memory>

#include "apps/AppOrder.hpp"
#include "apps/AppOrderMath.hpp"
#include "apps/AppRegistry.hpp"
#include "apps/FindScene.hpp"
#include "apps/Services.hpp"
#include "core/App.hpp"
#include "core/Clock.hpp"
#include "core/Date.hpp"
#include "core/DebugOpen.hpp"
#include "core/Lock.hpp"
#include "core/Settings.hpp"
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
        app.toast("Set a lock in Settings first");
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
constexpr float kIconX = (kCellW - kTile) * 0.5f;   // tile icon inside its cell
constexpr float kIconY = 4.0f;
constexpr float kLabelY = 47.0f;   // app name, below the icon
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

// Quick-action menu: a header with the app, its actions, then "Rearrange apps".
constexpr float kMenuW = 164.0f;
constexpr float kMenuHeadH = 30.0f;
constexpr float kMenuItemH = 28.0f;
constexpr float kMenuSepH = 6.0f;     // thicker divider above "Rearrange apps"
constexpr float kMenuEdge = 4.0f;     // keep this far from the screen edges

// Rearranging
constexpr float kEdgeZone = 14.0f;    // drag a tile this close to a side to turn the page
constexpr float kEdgeWait = 0.5f;     // ...for this long
constexpr float kWobble = 0.045f;     // radians (about 2.5 degrees)

// Cell origin of a slot on its own page (add page * kPageW for page space).
void slotOrigin(int slot, float& x, float& y)
{
    const int s = slot % kPerPage;
    x = (s % kCols) * kCellW;
    y = kGridTop + (s / kCols) * kRowH;
}

float easeOut(float t) { return 1.0f - (1.0f - t) * (1.0f - t); }

} // namespace

LauncherScene::LauncherScene() : order_(appOrder::get())
{
    posX_.assign(order_.size(), 0.0f);
    posY_.assign(order_.size(), 0.0f);
    animate(0.0f);   // tiles start in their slots
}

int LauncherScene::cellAt(int x, int y) const
{
    if (y < kGridTop || y >= kGridBottom || x < 0 || x >= kCols * kCellW) return -1;
    int col = (int)(x / kCellW);
    int row = (int)((y - kGridTop) / kRowH);
    int i = page_ * kPerPage + row * kCols + col;
    return (i >= 0 && i < (int)order_.size()) ? i : -1;
}

bool LauncherScene::onIcon(int x, int y) const
{
    const int slot = cellAt(x, y);
    if (slot < 0) return false;
    float cx, cy;
    slotOrigin(slot, cx, cy);
    const float m = 6.0f;   // a little slack around the icon
    return x >= cx + kIconX - m && x < cx + kIconX + kTile + m && y >= cy + kIconY - m && y < cy + kIconY + kTile + m;
}

int LauncherScene::pageCount() const
{
    return ((int)order_.size() + kPerPage - 1) / kPerPage;
}

int LauncherScene::slotOfApp(int app) const
{
    for (int i = 0; i < (int)order_.size(); i++)
        if (order_[i] == app) return i;
    return 0;
}

void LauncherScene::goToPage(int page, bool keepSlot)
{
    page = std::max(0, std::min(pageCount() - 1, page));
    if (page == page_) return;
    if (keepSlot) {
        const int slot = selected_ % kPerPage;
        selected_ = std::min((int)order_.size() - 1, page * kPerPage + slot);
    }
    page_ = page;
    sound::play(Sfx::Tap);
}

void LauncherScene::open(App& app, int slot)
{
    sound::play(Sfx::Open);
    app.push(apps::create(appAt(slot)));
}

void LauncherScene::onResume(App& app)
{
    (void)app;
    // Something opened over us (an app from the C-stick menu, the lock
    // screen...): come back to a plain launcher.
    menuOpen_ = false;
    menuTouch_ = false;
    menuT_ = 0.0f;
    glance_.invalidate();   // the app may have changed what's due
    if (editing_) {
        drop(false);
        editing_ = false;
    }
}

// D-pad / Circle Pad / L / R. Left/right run across page edges.
void LauncherScene::navigate(const Input& in)
{
    const int n = (int)order_.size();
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
}

// Swipes and taps beside the page dots turn the page; the grid eases toward it.
void LauncherScene::updatePaging(const Input& in, float dt)
{
    const float dragX = (in.touching && swiping_) ? (float)(in.x - in.startX) : 0.0f;
    if (in.touchUp && swiping_) {
        const int dx = in.x - in.startX, dy = in.y - in.startY;
        if (std::abs(dx) >= kSwipeMin && std::abs(dx) > std::abs(dy)) goToPage(page_ + (dx < 0 ? 1 : -1), true);
        swiping_ = false;
    }
    if (in.tap && pageCount() > 1 && in.startY >= kGridBottom && in.startY < kDockY - 4) {
        goToPage(page_ + (in.x >= kPageW * 0.5f ? 1 : -1), true);
    }

    // Rubber-banded past the first/last page while dragging.
    float target = page_ * kPageW - dragX;
    const float maxScroll = (pageCount() - 1) * kPageW;
    if (target < 0) target *= 0.35f;
    if (target > maxScroll) target = maxScroll + (target - maxScroll) * 0.35f;
    if (in.touching && swiping_) scroll_ = target;
    else scroll_ += (target - scroll_) * std::min(1.0f, dt * 14.0f);
    if (std::fabs(target - scroll_) < 0.5f) scroll_ = target;

    // Keep the selection on the page shown (a swipe can move off it).
    const int n = (int)order_.size();
    if (selected_ / kPerPage != page_) selected_ = std::min(n - 1, page_ * kPerPage + selected_ % kPerPage);
}

// Tiles glide toward their slots (others make room while one is moved).
void LauncherScene::animate(float dt)
{
    const float k = std::min(1.0f, dt * 16.0f);
    for (int i = 0; i < (int)order_.size(); i++) {
        const int a = order_[i];
        if (a == lifted_ && dragTouch_) continue;   // follows the stylus
        float x, y;
        slotOrigin(i, x, y);
        x += (i / kPerPage) * kPageW;
        if (!posReady_) {
            posX_[a] = x;
            posY_[a] = y;
        } else {
            posX_[a] += (x - posX_[a]) * k;
            posY_[a] += (y - posY_[a]) * k;
            if (std::fabs(x - posX_[a]) < 0.3f && std::fabs(y - posY_[a]) < 0.3f) { posX_[a] = x; posY_[a] = y; }
        }
    }
    posReady_ = true;
    menuT_ = menuOpen_ ? std::min(1.0f, menuT_ + dt / 0.14f) : std::max(0.0f, menuT_ - dt / 0.12f);
    editT_ = editing_ ? std::min(1.0f, editT_ + dt / 0.2f) : std::max(0.0f, editT_ - dt / 0.2f);
}

void LauncherScene::update(App& app, const Input& in, float dt)
{
    t_ += dt;
    if (!started_) {   // screenshots
        started_ = true;
        if (debugFlag("/page2") && pageCount() > 1) { page_ = 1; selected_ = kPerPage; scroll_ = kPageW; }
        if (debugFlag("/menu")) openMenu(selected_, false);
        if (debugFlag("/edit")) startEditing();
    }
    if (settings().homeGlance) glance_.update();

    if (menuOpen_) {
        updateMenu(app, in);
        scroll_ += (page_ * kPageW - scroll_) * std::min(1.0f, dt * 14.0f);   // settle a page turn under way
        if (std::fabs(page_ * kPageW - scroll_) < 0.5f) scroll_ = page_ * kPageW;
    } else if (editing_) updateEditing(app, in, dt);
    else {
        navigate(in);
        if (in.touchDown) swiping_ = in.startY < kGridBottom + 10;
        updatePaging(in, dt);

        if (in.pressed(KEY_A)) open(app, selected_);
        else if (in.pressed(KEY_X)) openMenu(selected_, false);
        if (in.pressed(KEY_START)) app.quit();
        exitHeld_ = in.holdingIn(kExitX, kDockY + 3, kExitW, kDockBtnH - 6);
        if (in.pressed(KEY_Y)) { sound::play(Sfx::Open); app.push(std::make_unique<FindScene>()); }
        if (in.pressed(KEY_SELECT)) lockOrExplain(app);

        // Touch: highlight on press, quick actions on a long press, open on a clean tap.
        if (in.touchDown) {
            int hit = cellAt(in.x, in.y);
            if (hit >= 0) selected_ = hit;
        }
        if (in.longPress) {
            const int hit = cellAt(in.startX, in.startY);
            if (hit >= 0 && hit == cellAt(in.x, in.y)) {
                in.consumeLongPress();   // lifting the stylus won't also open the app
                swiping_ = false;
                selected_ = hit;
                openMenu(hit, true);
            }
        }
        if (in.tap) {
            int hit = cellAt(in.x, in.y);
            if (hit >= 0 && hit == cellAt(in.startX, in.startY)) open(app, hit);
            if (in.tappedIn(kFindX, kDockY, kDockBtnW, kDockBtnH)) { sound::play(Sfx::Open); app.push(std::make_unique<FindScene>()); }
            if (in.tappedIn(kLockX, kDockY, kDockBtnW, kDockBtnH)) lockOrExplain(app);
            if (in.tappedIn(kExitX, kDockY + 3, kExitW, kDockBtnH - 6)) { app.quit(); return; }
        }

        pressedCell_ = (in.touching && !in.dragged && !menuOpen_) ? cellAt(in.startX, in.startY) : -1;
        if (pressedCell_ >= 0 && cellAt(in.x, in.y) != pressedCell_) pressedCell_ = -1;
        findHeld_ = in.holdingIn(kFindX, kDockY, kDockBtnW, kDockBtnH);
        lockHeld_ = in.holdingIn(kLockX, kDockY, kDockBtnW, kDockBtnH);
    }
    animate(dt);
}

// ---------------------------------------------------------------- quick menu

void LauncherScene::openMenu(int slot, bool byTouch)
{
    if (slot < 0 || slot >= (int)order_.size()) return;
    menuOpen_ = true;
    menuSlot_ = slot;
    selected_ = slot;
    menuActs_ = quick::actionsFor(appAt(slot));
    menuSel_ = byTouch ? -1 : 0;
    menuHover_ = -1;
    menuTouch_ = byTouch;
    menuT_ = 0.0f;
    pressedCell_ = -1;
    exitHeld_ = findHeld_ = lockHeld_ = false;
    sound::play(Sfx::Open);
}

void LauncherScene::closeMenu()
{
    menuOpen_ = false;
    menuTouch_ = false;
    menuHover_ = -1;
    sound::play(Sfx::Close);
}

void LauncherScene::menuRect(float& x, float& y, float& w, float& h) const
{
    float cx, cy;
    slotOrigin(menuSlot_, cx, cy);
    const float tx = cx + kIconX, ty = cy + kIconY;
    const int col = (menuSlot_ % kPerPage) % kCols;
    w = kMenuW;
    h = kMenuHeadH + menuRows() * kMenuItemH + kMenuSepH;
    const float bottom = Gfx::kH - kMenuEdge;
    // Under the tile (below its name), else above it, else beside it.
    x = std::clamp(tx + kTile * 0.5f - w * 0.5f, kMenuEdge, kPageW - kMenuEdge - w);
    y = cy + kRowH - 2;
    if (y + h <= bottom) return;
    y = ty - 6 - h;
    if (y >= kMenuEdge) return;
    y = std::clamp(ty + kTile * 0.5f - h * 0.5f, kMenuEdge, bottom - h);
    x = col < kCols / 2 ? cx + kCellW - 8 : cx + 8 - w;
}

bool LauncherScene::menuRowRect(int row, float& x, float& y, float& w, float& h) const
{
    if (row < 0 || row >= menuRows()) return false;
    float mx, my, mw, mh;
    menuRect(mx, my, mw, mh);
    x = mx;
    w = mw;
    h = kMenuItemH;
    y = my + kMenuHeadH + row * kMenuItemH + (row == menuRows() - 1 ? kMenuSepH : 0.0f);
    return true;
}

int LauncherScene::menuRowAt(int px, int py) const
{
    for (int r = 0; r < menuRows(); r++) {
        float x, y, w, h;
        menuRowRect(r, x, y, w, h);
        if (px >= x && px < x + w && py >= y && py < y + h) return r;
    }
    return -1;
}

void LauncherScene::runMenuRow(App& app, int row)
{
    menuOpen_ = false;
    menuTouch_ = false;
    menuT_ = 0.0f;   // gone at once: the app opening takes over the screen
    if (row < (int)menuActs_.size()) quick::run(app, menuActs_[row].id);
    else startEditing();
}

void LauncherScene::updateMenu(App& app, const Input& in)
{
    const int rows = menuRows();
    float mx, my, mw, mh;
    menuRect(mx, my, mw, mh);
    const bool startedInMenu = in.startX >= mx && in.startX < mx + mw && in.startY >= my && in.startY < my + mh;

    // The long press that opened the menu can slide onto an action and let go
    // there; later touches pick an action with a tap. A tap elsewhere closes it.
    menuHover_ = (in.touching && (menuTouch_ || startedInMenu)) ? menuRowAt(in.x, in.y) : -1;
    if (menuTouch_ && in.touchUp) {
        menuTouch_ = false;
        const int r = menuRowAt(in.x, in.y);
        if (r >= 0) { runMenuRow(app, r); return; }
    } else if (in.tap) {
        const int r = menuRowAt(in.x, in.y);
        if (r >= 0 && r == menuRowAt(in.startX, in.startY)) { runMenuRow(app, r); return; }
        if (!startedInMenu) { closeMenu(); return; }
    }

    if (in.repeated(KEY_UP)) menuSel_ = menuSel_ < 0 ? rows - 1 : std::max(0, menuSel_ - 1);
    if (in.repeated(KEY_DOWN)) menuSel_ = menuSel_ < 0 ? 0 : std::min(rows - 1, menuSel_ + 1);
    if (in.pressed(KEY_A)) {
        if (menuSel_ >= 0) { runMenuRow(app, menuSel_); return; }
        menuSel_ = 0;
    }
    if (in.pressed(KEY_B | KEY_X | KEY_START | KEY_Y)) closeMenu();
}

void LauncherScene::drawMenu(Gfx& g)
{
    if (menuT_ <= 0.0f || menuSlot_ < 0) return;
    const float e = easeOut(menuT_);
    float x, y, w, h;
    menuRect(x, y, w, h);

    // Grows out of the tile.
    float cx, cy;
    slotOrigin(menuSlot_, cx, cy);
    const float ax = cx + kCellW * 0.5f, ay = cy + kIconY + kTile * 0.5f;
    const float s = 0.75f + 0.25f * e;
    C3D_Mtx saved;
    C2D_ViewSave(&saved);
    C2D_ViewTranslate(ax, ay);
    C2D_ViewScale(s, s);
    C2D_ViewTranslate(-ax, -ay);

    const AppInfo& info = apps::get(appAt(menuSlot_));
    g.roundRect(x, y + 3, w, h, 12, fade(hex(0x0E1A26, 0x50), e));
    g.roundRectV(x, y, w, h, 12, fade(ui(hex(0xFFFFFF, 0xF8)), e), fade(ui(hex(0xEEF3F8, 0xF8)), e));

    // Header: the app.
    drawAppTile(g, info.icon, x + 8, y + 6, 18, fade(info.colorTop, e), fade(info.colorBottom, e));
    g.textFit(info.name, x + 32, y + (kMenuHeadH - g.lineHeight(0.5f)) * 0.5f, w - 40, 0.5f, fade(kInkSoft, e));
    g.rect(x, y + kMenuHeadH - 1, w, 1, fade(inkA(0x18), e));

    for (int r = 0; r < menuRows(); r++) {
        float rx, ry, rw, rh;
        menuRowRect(r, rx, ry, rw, rh);
        const bool last = r == menuRows() - 1;
        if (last) g.rect(rx, ry - kMenuSepH, rw, kMenuSepH, fade(inkA(0x10), e));
        else if (r > 0) g.rect(rx + 10, ry, rw - 20, 1, fade(inkA(0x14), e));
        if (r == menuHover_ || (r == menuSel_ && menuHover_ < 0)) {
            const u32 hi = r == menuHover_ ? ui(hex(0xDCE6EF)) : fade(kAccent, 0.18f);
            if (last) g.roundRect(rx + 3, ry + 2, rw - 6, rh - 5, 9, fade(hi, e));
            else g.rect(rx + 3, ry + 1, rw - 6, rh - 2, fade(hi, e));
        }
        const char* label = last ? "Rearrange apps" : menuActs_[r].label.c_str();
        const float ty = ry + (rh - g.lineHeight(0.5f)) * 0.5f;
        g.textFit(label, rx + 12, ty, rw - 44, 0.5f, fade(kInk, e));

        // A small glyph on the right, as iOS does: + for new things, a grid
        // for rearranging, otherwise the app's own icon.
        const float gx = rx + rw - 18, gy = ry + rh * 0.5f;
        const u32 ink = fade(kAccentDeep, e);
        if (last) {
            for (int q = 0; q < 4; q++)
                g.roundRect(gx - 7 + (q % 2) * 8, gy - 7 + (q / 2) * 8, 6, 6, 1.5f, ink);
        } else if (menuActs_[r].creates) {
            g.rect(gx - 6, gy - 1, 12, 2.5f, ink);
            g.rect(gx - 1.25f, gy - 6, 2.5f, 12, ink);
        } else {
            drawIcon(g, info.icon, gx, gy, 18, ink, fade(ui(hex(0xF4F8FB)), e));
        }
    }
    C2D_ViewRestore(&saved);
}

// ---------------------------------------------------------------- rearranging

void LauncherScene::startEditing()
{
    editing_ = true;
    lifted_ = -1;
    dragTouch_ = false;
    pressSlot_ = -1;
    swiping_ = false;
    pressedCell_ = -1;
    exitHeld_ = findHeld_ = lockHeld_ = false;
    sound::play(Sfx::Toggle);
}

void LauncherScene::stopEditing()
{
    drop(false);
    editing_ = false;
    doneHeld_ = resetHeld_ = false;
    sound::play(Sfx::Close);
}

void LauncherScene::lift(int slot, bool byTouch)
{
    if (slot < 0 || slot >= (int)order_.size()) return;
    lifted_ = appAt(slot);
    dragTouch_ = byTouch;
    before_ = order_;
    selected_ = slot;
    edgeTime_ = 0.0f;
    sound::play(Sfx::Tap);
}

void LauncherScene::drop(bool cancel)
{
    if (lifted_ < 0) return;
    if (cancel) {
        order_ = before_;
        sound::play(Sfx::Close);
    } else {
        if (order_ != before_) appOrder::set(order_);
        sound::play(Sfx::Toggle);
    }
    selected_ = slotOfApp(lifted_);
    page_ = selected_ / kPerPage;
    lifted_ = -1;
    dragTouch_ = false;
    pressSlot_ = -1;
    edgeTime_ = 0.0f;
}

void LauncherScene::updateEditing(App& app, const Input& in, float dt)
{
    const int n = (int)order_.size();

    // Buttons: A picks the selected tile up, the D-pad (and L/R) carry it,
    // A puts it down and B puts it back. B, START or Done end rearranging.
    if (lifted_ >= 0 && !dragTouch_) {
        if (in.pressed(KEY_A)) drop(false);
        else if (in.pressed(KEY_B)) drop(true);
        else if (in.pressed(KEY_START)) { stopEditing(); return; }
        else {
            const int was = selected_;
            navigate(in);
            if (selected_ != was) appOrder::move(order_, was, selected_);
        }
    } else if (lifted_ < 0) {
        navigate(in);
        if (in.pressed(KEY_A)) lift(selected_, false);
        else if (in.pressed(KEY_B | KEY_START)) { stopEditing(); return; }
        else if (in.pressed(KEY_Y)) {
            if (appOrder::isCustom()) {
                appOrder::reset();
                order_ = appOrder::get();
                sound::play(Sfx::Toggle);
                app.toast("Apps are back in their original order");
            } else {
                sound::play(Sfx::Error);
                app.toast("Apps are already in their original order");
            }
        }
    }

    // Touch: drag a tile by its icon; swipe elsewhere to turn the page.
    if (in.touchDown) {
        if (lifted_ >= 0 && !dragTouch_) drop(false);   // a tile carried with the buttons lands first
        pressSlot_ = onIcon(in.x, in.y) ? cellAt(in.x, in.y) : -1;
        if (pressSlot_ >= 0) selected_ = pressSlot_;
        swiping_ = pressSlot_ < 0 && in.startY < kGridBottom + 10;
    }
    if (lifted_ < 0 && pressSlot_ >= 0 && in.touching && in.dragged) {
        float cx, cy;
        slotOrigin(pressSlot_, cx, cy);
        grabX_ = in.startX - cx;
        grabY_ = in.startY - cy;
        lift(pressSlot_, true);
    }
    if (dragTouch_) {
        if (in.touching) {
            dragX_ = in.x - grabX_;
            dragY_ = in.y - grabY_;
            // Other pages: hold the tile at a side of the screen, or L / R.
            if (in.x < kEdgeZone || in.x >= kPageW - kEdgeZone) {
                edgeTime_ += dt;
                if (edgeTime_ >= kEdgeWait) {
                    goToPage(page_ + (in.x < kEdgeZone ? -1 : 1), false);
                    edgeTime_ = -0.4f;   // a moment before it turns again
                }
            } else {
                edgeTime_ = 0.0f;
            }
            if (in.pressed(KEY_L)) goToPage(page_ - 1, false);
            if (in.pressed(KEY_R)) goToPage(page_ + 1, false);

            // The slot under the tile's middle; the others shift to make room.
            const float mx = dragX_ + kCellW * 0.5f, my = dragY_ + kIconY + kTile * 0.5f;
            const int col = std::clamp((int)std::floor(mx / kCellW), 0, kCols - 1);
            const int row = std::clamp((int)std::floor((my - kGridTop) / kRowH), 0, kRows - 1);
            const int target = std::min(n - 1, page_ * kPerPage + row * kCols + col);
            const int cur = slotOfApp(lifted_);
            if (target != cur) appOrder::move(order_, cur, target);
            selected_ = target;
            posX_[lifted_] = dragX_ + scroll_;
            posY_[lifted_] = dragY_;
        } else {
            drop(false);
        }
    }
    updatePaging(in, dt);
    if (lifted_ >= 0) selected_ = slotOfApp(lifted_);
    if (!in.touching) pressSlot_ = -1;

    // Dock: Reset order and Done.
    doneHeld_ = in.holdingIn(kLockX, kDockY, kDockBtnW, kDockBtnH);
    resetHeld_ = in.holdingIn(kFindX, kDockY + 3, kDockBtnW, kDockBtnH - 6);
    if (in.tappedIn(kLockX, kDockY, kDockBtnW, kDockBtnH)) { stopEditing(); return; }
    if (in.tappedIn(kFindX, kDockY + 3, kDockBtnW, kDockBtnH - 6)) {
        if (appOrder::isCustom()) {
            appOrder::reset();
            order_ = appOrder::get();
            sound::play(Sfx::Toggle);
            app.toast("Apps are back in their original order");
        } else {
            sound::play(Sfx::Error);
            app.toast("Apps are already in their original order");
        }
    }
}

// ---------------------------------------------------------------- drawing

void LauncherScene::drawTop(Gfx& g)
{
    if (settings().homeGlance && !editing_) {
        drawGlanceTop(g);
        return;
    }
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

    // --- Selected app card (or, while rearranging, what to do) -----------
    g.setDepth(depth::kPanel);
    drawPanel(g, 14, 146, 372, 84);
    if (editing_) {
        if (lifted_ >= 0) {
            // The tile being moved floats out of the screen in 3D.
            const AppInfo& app = apps::get(lifted_);
            g.setDepth(2.0f);
            g.roundRect(28, 166, 54, 54, 13, hex(0x0E1A26, 0x30));
            drawAppTile(g, app.icon, 24, 157, 54, app.colorTop, app.colorBottom);
            g.setDepth(depth::kContent);
            char title[48];
            snprintf(title, sizeof title, "Moving %s", app.name);
            g.text(title, 94, 153, 0.75f, kInk);
            g.textWrapped(dragTouch_ ? "Lift the stylus to put it down. Hold it at a side of the screen (or press L/R) for another page."
                                     : "Move it with the D-Pad (L/R: other pages).",
                          94, 178, 0.48f, kInkSoft, 280);
            if (!dragTouch_) g.text("\xEE\x80\x81 Put back   \xEE\x80\x80 Drop", 376, 211, 0.45f, kInkSoft, Align::Right);
        } else {
            g.setDepth(depth::kContent);
            // A little 2 x 2 grid of tiles as the card's picture.
            for (int q = 0; q < 4; q++) {
                const AppInfo& a = apps::get(order_[q % order_.size()]);
                const float wob = kWobble * 40.0f * sinf(t_ * 15.0f + q * 1.7f);
                drawAppTile(g, a.icon, 28 + (q % 2) * 28 + wob, 156 + (q / 2) * 28, 24, a.colorTop, a.colorBottom);
            }
            g.text("Rearrange apps", 94, 153, 0.75f, kInk);
            g.textWrapped("Drag a tile by its icon to move it. Swipe below the icons, or press L/R, for other pages.",
                          94, 178, 0.48f, kInkSoft, 280);
            g.text("\xEE\x80\x83 Reset order   \xEE\x80\x80 Pick up   \xEE\x80\x81 Done", 376, 211, 0.45f, kInkSoft, Align::Right);
        }
        return;
    }
    const AppInfo& app = apps::get(appAt(selected_));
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
    g.text(menuOpen_ ? "\xEE\x80\x80 Choose   \xEE\x80\x81 Close" : "\xEE\x80\x82 Actions   \xEE\x80\x80 Open",
           376, 211, 0.45f, kInkSoft, Align::Right);
}

// Home screen top with the summary: the clock (smaller when there's a lot to
// show), today at a glance, and the selected app as a strip at the bottom
// with the same A / X prompts.
void LauncherScene::drawGlanceTop(Gfx& g)
{
    const LocalTime now = rtc::now();
    const bool shown = glance_.ready() && !lock::showing();
    const int n = shown ? glance_.count() : 0;
    const bool compact = n > 2;

    BigClockStyle clockStyle;
    clockStyle.on = kInk;
    clockStyle.off = kInkGhost;
    clockStyle.accent = kAccentDeep;
    char date[48];
    rtc::formatLongDate(date, sizeof date, now);
    float panelY;
    if (compact) {
        // Clock on the left, the date on the right.
        clockStyle.size = 0.6f;
        g.setDepth(depth::kHero);
        drawBigClock(g, 104, 27, now, clockStyle);
        g.setDepth(depth::kContent);
        g.text(rtc::weekdayName(now.weekday), 384, 28, 0.62f, kInk, Align::Right);
        char md[32];
        snprintf(md, sizeof md, "%s", date::monthDay(now.month + 1, now.day, true).c_str());
        g.text(md, 384, 50, 0.52f, kInkSoft, Align::Right);
        panelY = 76;
    } else {
        clockStyle.size = 0.78f;
        g.setDepth(depth::kHero);
        drawBigClock(g, Gfx::kTopW * 0.5f, 26, now, clockStyle);
        g.setDepth(depth::kContent);
        g.text(date, Gfx::kTopW * 0.5f, 84, 0.56f, kInkSoft, Align::Center);
        panelY = 108;
    }

    // --- Today at a glance ----------------------------------------------
    const float panelBottom = 178;
    if (shown) {
        const float ph = panelBottom - panelY;
        g.setDepth(depth::kPanel);
        drawPanel(g, 14, panelY, 372, ph);
        g.setDepth(depth::kContent);
        if (n == 0) {
            g.text("Nothing coming up", Gfx::kTopW * 0.5f, panelY + ph * 0.5f - 18, 0.55f, kInk, Align::Center);
            g.text("Alarms, events and to-dos due today will show up here.", Gfx::kTopW * 0.5f, panelY + ph * 0.5f + 2,
                   0.44f, kInkSoft, Align::Center);
        } else {
            const float rowH = compact ? 23.0f : 26.0f;
            glance_.draw(g, 26, panelY + (ph - n * rowH) * 0.5f, 348, rowH);
        }
    }

    // --- Selected app strip -----------------------------------------------
    const AppInfo& app = apps::get(appAt(selected_));
    g.setDepth(depth::kPanel);
    drawPanel(g, 14, 184, 372, 50);
    g.setDepth(depth::kContent);
    drawAppTile(g, app.icon, 24, 191, 36, app.colorTop, app.colorBottom);
    g.text(app.name, 70, 187, 0.58f, kInk);
    g.text(menuOpen_ ? "\xEE\x80\x80 Choose   \xEE\x80\x81 Close" : "\xEE\x80\x82 Actions   \xEE\x80\x80 Open",
           376, 190, 0.45f, kInkSoft, Align::Right);
    g.textWrapped(app.blurb, 70, 207, 0.42f, kInkSoft, 306);
}

// One tile at cell origin (cx, cy) on screen; scale and angle (radians,
// about the icon's middle) for the wobble and lifted looks.
void LauncherScene::drawTile(Gfx& g, int app, float cx, float cy, float scale, float angle, bool selected, bool label)
{
    const AppInfo& info = apps::get(app);
    const float pulse = 0.5f + 0.5f * sinf(t_ * 4.0f);
    if (selected) {
        // Around both the icon and its name.
        g.roundRect(cx + 3, cy - 1, kCellW - 6, kRowH + 2, 12, fade(kAccent, 0.55f + 0.35f * pulse));
        g.roundRect(cx + 5, cy + 1, kCellW - 10, kRowH - 2, 10, ui(hex(0xFFFFFF, 0xE0)));
    }
    const float size = kTile * scale;
    const float mx = cx + kCellW * 0.5f, my = cy + kIconY + kTile * 0.5f;
    if (scale > 1.01f)   // lifted: a soft shadow below
        g.roundRect(mx - size * 0.5f + 2, my - size * 0.5f + 6, size, size, size * 0.24f, hex(0x0E1A26, 0x38));
    if (angle != 0.0f) {
        C3D_Mtx saved;
        C2D_ViewSave(&saved);
        C2D_ViewTranslate(mx, my);
        C2D_ViewRotate(angle);
        C2D_ViewTranslate(-mx, -my);
        drawAppTile(g, info.icon, mx - size * 0.5f, my - size * 0.5f, size, info.colorTop, info.colorBottom);
        C2D_ViewRestore(&saved);
    } else {
        drawAppTile(g, info.icon, mx - size * 0.5f, my - size * 0.5f, size, info.colorTop, info.colorBottom);
    }
    if (label)
        g.text(info.name, mx, cy + kLabelY + (size - kTile) * 0.5f, 0.42f, selected ? kInk : kInkSoft, Align::Center);
}

void LauncherScene::drawBottom(Gfx& g)
{
    const int n = (int)order_.size();
    const float pulse = 0.5f + 0.5f * sinf(t_ * 4.0f);
    const bool showSel = !(menuT_ > 0.0f);

    for (int i = 0; i < n; i++) {
        const int a = order_[i];
        if (a == lifted_) continue;   // drawn last, above the others
        const float cx = std::round(posX_[a] - scroll_), cy = posY_[a];
        if (cx <= -kCellW || cx >= kPageW) continue;

        if (editT_ > 0.0f) {   // wobbling while rearranging, each tile to its own beat
            const float angle = editT_ * kWobble * sinf(t_ * 15.0f + a * 1.7f);
            drawTile(g, a, cx, cy + editT_ * 0.6f * sinf(t_ * 13.0f + a * 2.3f), 1.0f, angle, i == selected_ && showSel, true);
            continue;
        }
        const bool pressed = (i == pressedCell_);
        const bool sel = i == selected_ && showSel;
        const float lift = (sel && !pressed) ? 1.5f * pulse : 0.0f;
        drawTile(g, a, cx, cy - lift, pressed ? 0.9f : 1.0f, 0.0f, sel, false);
        g.text(apps::get(a).name, cx + kCellW * 0.5f, cy - lift + kLabelY, 0.42f, sel ? kInk : kInkSoft, Align::Center);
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
    if (editing_) {
        drawChip(g, kFindX, kDockY + 3, kDockBtnW, kDockBtnH - 6, "Reset order", false, resetHeld_, kAccentDeep);
        g.text("Drag to move", Gfx::kBottomW * 0.5f, kDockY + (kDockBtnH - g.lineHeight(0.42f)) * 0.5f, 0.42f,
               kInkSoft, Align::Center);
        drawButton(g, kLockX, kDockY, kDockBtnW, kDockBtnH, "Done", doneHeld_, kAccentDeep);
    } else {
        drawIconButton(g, kFindX, kDockY, kDockBtnW, kDockBtnH, IconId::Find, "Find", findHeld_, kAccentDeep);
        drawIconButton(g, kLockX, kDockY, kDockBtnW, kDockBtnH, IconId::Lock, "Lock", lockHeld_, kAccentDeep);
        drawChip(g, kExitX, kDockY + 3, kExitW, kDockBtnH - 6, "Exit", false, exitHeld_, kAccentDeep);
    }

    // The tile being moved, a size up, over everything.
    if (lifted_ >= 0) {
        const float cx = dragTouch_ ? dragX_ : std::round(posX_[lifted_] - scroll_);
        const float cy = dragTouch_ ? dragY_ : posY_[lifted_] - 3;
        drawTile(g, lifted_, cx, cy, 1.15f, 0.0f, !dragTouch_, true);
    }

    // Quick-action menu: the screen dims, the tile pops up, the menu grows out of it.
    if (menuT_ > 0.0f && menuSlot_ >= 0 && menuSlot_ < n) {
        const float e = easeOut(menuT_);
        g.rect(0, 0, g.width(), g.height(), fade(hex(0x0E1A26, 0xFF), 0.42f * e));
        float cx, cy;
        slotOrigin(menuSlot_, cx, cy);
        cx = std::round(cx + (menuSlot_ / kPerPage) * kPageW - scroll_);
        drawTile(g, appAt(menuSlot_), cx, cy - 2 * e, 1.0f + 0.12f * e, 0.0f, false, false);
        drawMenu(g);
    }
}
