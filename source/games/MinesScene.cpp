#include "games/MinesScene.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "core/App.hpp"
#include "core/Clock.hpp"
#include "core/DebugOpen.hpp"
#include "core/Input.hpp"
#include "core/Json.hpp"
#include "core/Sound.hpp"
#include "core/Storage.hpp"
#include "games/GameList.hpp"
#include "scenes/ActionSheetScene.hpp"
#include "scenes/DialogScene.hpp"
#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"

using namespace theme;
using mines::Board;

namespace {
const char* kFile = "games/mines.json";
const u32 kAccentMines = hex(0x2F9B73);

// The field's window on the touch screen, under the top bar.
constexpr float kVX = 0, kVY = 38, kVW = 320, kVH = 202;
constexpr float kCountX = 42, kSegX = 104, kSegW = 108, kTimeX = 218, kNewX = 270, kBarY = 6, kBarH = 26;
constexpr float kAgainX = 90, kAgainY = 204, kAgainW = 140, kAgainH = 30;

u32 tileTop() { return g_dark ? hex(0x4A8A66) : hex(0x8DD3A8); }
u32 tileBottom() { return g_dark ? hex(0x356B4E) : hex(0x5FB383); }
u32 soil() { return g_dark ? hex(0x28323C) : hex(0xF3EBDD); }
u32 soilLine() { return g_dark ? hex(0x1C242C) : hex(0xDCCFB8); }

u32 numberColor(int n)
{
    static const u32 kLight[9] = {0, hex(0x2F6FD6), hex(0x2E8C4A), hex(0xD9453B), hex(0x6E45C0),
                                  hex(0xA94F22), hex(0x16878C), hex(0x33383E), hex(0x7A7F86)};
    static const u32 kDark[9] = {0, hex(0x79A8FF), hex(0x6FD08F), hex(0xFF7A70), hex(0xB59AFF),
                                 hex(0xF0A070), hex(0x5ED3D8), hex(0xE4ECF3), hex(0xA9B2BC)};
    return (g_dark ? kDark : kLight)[std::clamp(n, 0, 8)];
}

const char kDigits[9][2] = {"0", "1", "2", "3", "4", "5", "6", "7", "8"};

void fmtTime(char* out, size_t n, double secs)
{
    const long s = (long)secs;
    if (s >= 3600) snprintf(out, n, "%ld:%02ld:%02ld", s / 3600, (s / 60) % 60, s % 60);
    else snprintf(out, n, "%ld:%02ld", s / 60, s % 60);
}

uint64_t freshSeed() { return (uint64_t)rtc::nowMs() * 0x9E3779B97F4A7C15ull ^ svcGetSystemTick(); }

void drawMine(Gfx& g, float cx, float cy, float s)
{
    const float r = s * 0.24f;
    const u32 body = g_dark ? hex(0x0E1216) : hex(0x2A2F36);
    for (int k = 0; k < 4; k++) {
        const float a = k * 0.785398f;
        const float dx = std::cos(a) * r * 1.55f, dy = std::sin(a) * r * 1.55f;
        g.line(cx - dx, cy - dy, cx + dx, cy + dy, std::max(1.5f, s * 0.08f), body);
    }
    g.circle(cx, cy, r, body);
    g.circle(cx - r * 0.35f, cy - r * 0.35f, r * 0.3f, hex(0xFFFFFF, 0xC0));
}

void drawFlag(Gfx& g, float x, float y, float s)
{
    const float px = x + s * 0.38f, top = y + s * 0.2f, bottom = y + s * 0.78f;
    g.rect(px - s * 0.25f, bottom - 1, s * 0.5f, std::max(2.0f, s * 0.08f), g_dark ? hex(0xE4ECF3) : hex(0x33383E));
    g.rect(px, top, std::max(1.5f, s * 0.07f), bottom - top, g_dark ? hex(0xE4ECF3) : hex(0x33383E));
    g.tri(px + 1, top, px + 1, top + s * 0.32f, px + s * 0.42f, top + s * 0.16f, hex(0xF0503A));
}
} // namespace

MinesScene::MinesScene()
{
    demo_ = debugDemo();
    load();
    if (demo_) {
        // Screenshots: an Intermediate game under way, a few flags placed.
        sizeId_ = mines::Intermediate;
        board_.reset(sizeId_, 31);
        board_.dig(5, 9);
        int flagged = 0;
        for (int y = 0; y < board_.height() && flagged < 6; y++)
            for (int x = 0; x < board_.width() && flagged < 6; x++) {
                if (!board_.mine(x, y) || board_.flagged(x, y)) continue;
                bool nextToOpen = false;
                for (int dy = -1; dy <= 1; dy++)
                    for (int dx = -1; dx <= 1; dx++)
                        if (board_.inside(x + dx, y + dy) && board_.revealed(x + dx, y + dy)) nextToOpen = true;
                if (nextToOpen) { board_.toggleFlag(x, y); flagged++; }
            }
        board_.seconds = 74;
        curX_ = 6; curY_ = 9;
        cursorShown_ = true;
        camY_ = (curY_ + 0.5f) * cellPx() - kVH * 0.5f;
        clampCamera();
    }
    aptHook(&hook_, aptHookCb, this);
}

MinesScene::~MinesScene()
{
    aptUnhook(&hook_);
    save();
}

void MinesScene::aptHookCb(APT_HookType hook, void* self)
{
    if (hook != APTHOOK_ONSUSPEND && hook != APTHOOK_ONSLEEP && hook != APTHOOK_ONEXIT) return;
    ((MinesScene*)self)->save();
    storage::flushFor(1000);
}

// --- saving -------------------------------------------------------------------

void MinesScene::load()
{
    board_.reset(mines::Beginner, freshSeed());
    json::Ref root = json::load(storage::path(kFile));
    if (!root) return;
    json_t* r = root.get();
    for (int s = 0; s < mines::kSizes; s++) {
        char key[16];
        snprintf(key, sizeof key, "best%d", s);
        best_[s] = std::max(0.0, json::real(r, key, 0));
        snprintf(key, sizeof key, "won%d", s);
        won_[s] = (int)std::max(0LL, json::integer(r, key, 0));
        snprintf(key, sizeof key, "played%d", s);
        played_[s] = (int)std::max(0LL, json::integer(r, key, 0));
    }
    sizeId_ = std::clamp((int)json::integer(r, "size", mines::Beginner), 0, mines::kSizes - 1);
    flagMode_ = json::boolean(r, "flagMode", false);
    Board b;
    const std::string text = json::str(r, "game");
    // A finished game isn't brought back: a fresh field of the same size.
    if (!text.empty() && b.load(text) && !b.over() && b.sizeId() == sizeId_) board_ = b;
    else board_.reset(sizeId_, freshSeed());
    curX_ = board_.width() / 2;
    curY_ = board_.height() / 2;
    showCursor();
}

void MinesScene::save()
{
    if (demo_) return;
    storage::makeDir(storage::path("games"));
    json::Ref root(json_object());
    json_t* r = root.get();
    json::set(r, "version", 1);
    json::set(r, "size", sizeId_);
    json::set(r, "flagMode", flagMode_);
    json::set(r, "game", board_.save());
    for (int s = 0; s < mines::kSizes; s++) {
        char key[16];
        snprintf(key, sizeof key, "best%d", s);
        json::set(r, key, best_[s]);
        snprintf(key, sizeof key, "won%d", s);
        json::set(r, key, won_[s]);
        snprintf(key, sizeof key, "played%d", s);
        json::set(r, key, played_[s]);
    }
    const bool playing = board_.laid() && !board_.over();
    games::setHub(r, mines::hubSummary(playing ? &board_ : nullptr, best_, won_, played_));   // for the Games list
    json::save(storage::path(kFile), r);
}

// --- geometry -------------------------------------------------------------------

float MinesScene::cellPx() const { return board_.width() <= 9 && board_.height() <= 9 ? 22.0f : 20.0f; }

float MinesScene::originX() const
{
    return fieldW() <= kVW ? kVX + std::floor((kVW - fieldW()) * 0.5f) : kVX - camX_;
}

float MinesScene::originY() const
{
    return fieldH() <= kVH ? kVY + std::floor((kVH - fieldH()) * 0.5f) : kVY - camY_;
}

void MinesScene::clampCamera()
{
    camX_ = std::clamp(camX_, 0.0f, std::max(0.0f, fieldW() - kVW));
    camY_ = std::clamp(camY_, 0.0f, std::max(0.0f, fieldH() - kVH));
}

void MinesScene::showCursor()
{
    const float s = cellPx(), x = curX_ * s, y = curY_ * s;
    if (x < camX_ + s) camX_ = x - s;
    if (x + 2 * s > camX_ + kVW) camX_ = x + 2 * s - kVW;
    if (y < camY_ + s) camY_ = y - s;
    if (y + 2 * s > camY_ + kVH) camY_ = y + 2 * s - kVH;
    clampCamera();
}

bool MinesScene::cellAt(int px, int py, int& x, int& y) const
{
    if (px < kVX || px >= kVX + kVW || py < kVY || py >= kVY + kVH) return false;
    const float fx = px - originX(), fy = py - originY();
    if (fx < 0 || fy < 0) return false;
    x = (int)(fx / cellPx());
    y = (int)(fy / cellPx());
    return board_.inside(x, y);
}

// --- actions --------------------------------------------------------------------

void MinesScene::newGame(int sizeId)
{
    sizeId_ = std::clamp(sizeId, 0, mines::kSizes - 1);
    board_.reset(sizeId_, freshSeed());
    newBest_ = false;
    endFlash_ = 0;
    curX_ = board_.width() / 2;
    curY_ = board_.height() / 2;
    camX_ = (fieldW() - kVW) * 0.5f;
    camY_ = (fieldH() - kVH) * 0.5f;
    clampCamera();
    sound::play(Sfx::Open);
    save();
}

void MinesScene::askNewGame(App& app)
{
    std::vector<std::string> opts;
    for (int s = 0; s < mines::kSizes; s++) {
        const mines::Size& z = mines::size(s);
        char line[64];
        snprintf(line, sizeof line, "%s  (%d\u00D7%d, %d mines)", z.name, z.w, z.h, z.mines);
        opts.push_back(line);
    }
    sound::play(Sfx::Open);
    app.push(std::make_unique<ActionSheetScene>("New game", opts, sizeId_, [this](App& a, int c) {
        if (c < 0) return;
        if (!board_.laid() || board_.over()) { newGame(c); return; }
        a.push(std::make_unique<DialogScene>("Start a new game?", "The field you're playing will be lost.", "New game",
                                             "Keep playing", [this, c](App&, bool ok) { if (ok) newGame(c); }, true));
    }));
}

void MinesScene::act(App&, int x, int y, int how)
{
    if (board_.over() || !board_.inside(x, y)) return;
    if (how == 1) {
        if (board_.toggleFlag(x, y)) sound::play(Sfx::Toggle);
        return;
    }
    const bool wasLaid = board_.laid();
    const Board::Result r = how == 2 ? board_.chord(x, y) : board_.dig(x, y);
    if (!wasLaid && board_.laid() && board_.sizeId() >= 0) played_[board_.sizeId()]++;
    if (r == Board::Result::Opened) sound::play(Sfx::Tap);
    else if (r == Board::Result::Nothing && how == 0 && board_.flagged(x, y)) sound::play(Sfx::Error);
    if (r == Board::Result::Boom || r == Board::Result::Won) finished(r);
}

void MinesScene::finished(Board::Result r)
{
    endFlash_ = 1.0f;
    const int s = board_.sizeId();
    if (r == Board::Result::Won) {
        newBest_ = false;
        if (s >= 0) {
            won_[s]++;
            if (best_[s] <= 0 || board_.seconds < best_[s]) {
                newBest_ = best_[s] > 0;
                best_[s] = board_.seconds;
            }
        }
        sound::play(Sfx::Success);
    } else {
        sound::play(Sfx::Error);
    }
    save();
}

// --- update ---------------------------------------------------------------------

void MinesScene::update(App& app, const Input& in, float dt)
{
    if (board_.laid() && !board_.over()) board_.seconds += dt;
    if (endFlash_ > 0) endFlash_ = std::max(0.0f, endFlash_ - dt);

    if (back_.update(in) || in.pressed(KEY_B)) {
        sound::play(Sfx::Close);
        save();   // now, so the Games list shows it
        app.pop();
        return;
    }
    pressed_ = -1;
    if (in.holdingIn(kNewX, kBarY, 44, kBarH)) pressed_ = 0;
    if (board_.over() && in.holdingIn(kAgainX, kAgainY, kAgainW, kAgainH)) pressed_ = 1;

    if (in.pressed(KEY_SELECT) || in.tappedIn(kNewX, kBarY, 44, kBarH)) { askNewGame(app); return; }
    if (board_.over() && (in.pressed(KEY_A) || in.tappedIn(kAgainX, kAgainY, kAgainW, kAgainH))) {
        newGame(sizeId_);
        return;
    }
    const int seg = segmentedHit(in, kSegX, kBarY, kSegW, kBarH, 2);
    if (seg >= 0 && (seg == 1) != flagMode_) { flagMode_ = seg == 1; sound::play(Sfx::Toggle); }
    if (in.pressed(KEY_R)) { flagMode_ = !flagMode_; sound::play(Sfx::Toggle); }

    // Cursor.
    int dx = 0, dy = 0;
    if (in.repeated(KEY_DLEFT | KEY_CPAD_LEFT)) dx--;
    if (in.repeated(KEY_DRIGHT | KEY_CPAD_RIGHT)) dx++;
    if (in.repeated(KEY_DUP | KEY_CPAD_UP)) dy--;
    if (in.repeated(KEY_DDOWN | KEY_CPAD_DOWN)) dy++;
    if (dx || dy) {
        if (cursorShown_) {
            curX_ = std::clamp(curX_ + dx, 0, board_.width() - 1);
            curY_ = std::clamp(curY_ + dy, 0, board_.height() - 1);
        }
        cursorShown_ = true;
        showCursor();
    }
    if (in.pressed(KEY_A | KEY_X | KEY_Y)) {
        if (!cursorShown_) { cursorShown_ = true; showCursor(); }
        else if (in.pressed(KEY_A)) act(app, curX_, curY_, flagMode_ ? 1 : 0);
        else if (in.pressed(KEY_X)) act(app, curX_, curY_, 1);
        else act(app, curX_, curY_, 2);
    }

    // Touch: drag to scroll, tap to dig (or flag), hold to flag.
    if (in.touchDown) {
        fieldTouch_ = in.touchIn(kVX, kVY, kVW, kVH);
        dragCamX_ = camX_;
        dragCamY_ = camY_;
        if (fieldTouch_) cursorShown_ = false;
    }
    if (fieldTouch_ && in.touching && in.dragged) {
        camX_ = dragCamX_ - (in.x - in.startX);
        camY_ = dragCamY_ - (in.y - in.startY);
        clampCamera();
    }
    int cx, cy;
    if (fieldTouch_ && in.longPress && !in.dragged && cellAt(in.startX, in.startY, cx, cy)) {
        in.consumeLongPress();
        curX_ = cx; curY_ = cy;
        act(app, cx, cy, board_.revealed(cx, cy) ? 2 : 1);
    }
    if (fieldTouch_ && in.tap && cellAt(in.x, in.y, cx, cy)) {
        curX_ = cx; curY_ = cy;
        const bool flag = flagMode_ != ((in.held & KEY_L) != 0);
        if (board_.revealed(cx, cy)) act(app, cx, cy, 2);
        else act(app, cx, cy, flag ? 1 : 0);
    }
    if (in.touchUp) fieldTouch_ = false;

    // The cell under a still stylus looks pressed until it is lifted.
    pressX_ = pressY_ = -1;
    if (fieldTouch_ && in.touching && !in.dragged && !in.longPressed && !board_.over() && cellAt(in.startX, in.startY, cx, cy) &&
        !board_.revealed(cx, cy) && !board_.flagged(cx, cy) && !flagMode_ && !(in.held & KEY_L)) {
        pressX_ = cx;
        pressY_ = cy;
    }
}

// --- drawing --------------------------------------------------------------------

void MinesScene::drawCell(Gfx& g, int x, int y, float px, float py, float s, bool pressed)
{
    const bool lost = board_.lost();
    const bool open = board_.revealed(x, y);
    const bool mine = board_.mine(x, y);
    const bool flag = board_.flagged(x, y);
    const bool boom = lost && x == board_.explodedX() && y == board_.explodedY();
    const bool showMine = lost && mine && !flag;
    if (open || pressed || showMine) {
        g.rect(px, py, s, s, boom ? kDanger : soil());
        g.rect(px, py + s - 1, s, 1, soilLine());
        g.rect(px + s - 1, py, 1, s, soilLine());
        if (open) {
            const int n = board_.adjacent(x, y);
            if (n > 0) {
                const float ts = s * 0.03f;
                g.text(kDigits[n], px + s * 0.5f, py + (s - g.lineHeight(ts)) * 0.5f, ts, numberColor(n), Align::Center);
            }
        }
        if (showMine) drawMine(g, px + s * 0.5f, py + s * 0.5f, s);
        return;
    }
    // A raised turf tile.
    g.rect(px, py, s, s, soilLine());
    g.roundRectV(px + 0.5f, py + 0.5f, s - 1.5f, s - 1.5f, 3, tileTop(), tileBottom());
    g.rect(px + 3, py + 1.5f, s - 7, 1.5f, hex(0xFFFFFF, g_dark ? 0x30 : 0x70));
    if (flag) {
        drawFlag(g, px, py, s);
        if (lost && !mine) {   // a flag on a safe cell
            g.line(px + 3, py + 3, px + s - 4, py + s - 4, 2, kDanger);
            g.line(px + s - 4, py + 3, px + 3, py + s - 4, 2, kDanger);
        }
    }
}

void MinesScene::drawBottom(Gfx& g)
{
    const float s = cellPx(), ox = originX(), oy = originY();
    // The field, clipped to its window; only the visible cells are drawn.
    g.clip(kVX, kVY, kVW, kVH);
    if (fieldW() < kVW || fieldH() < kVH)
        g.roundRect(ox - 4, oy - 4, fieldW() + 8, fieldH() + 8, 6, g_dark ? hex(0x1C242C) : hex(0xC9BBA0));
    const int x0 = std::max(0, (int)((kVX - ox) / s)), y0 = std::max(0, (int)((kVY - oy) / s));
    const int x1 = std::min(board_.width() - 1, (int)((kVX + kVW - ox) / s));
    const int y1 = std::min(board_.height() - 1, (int)((kVY + kVH - oy) / s));
    // The cell under a still stylus looks pressed (before it is dug).
    const int px = pressX_, py = pressY_;
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++)
            drawCell(g, x, y, ox + x * s, oy + y * s, s, x == px && y == py);
    if (cursorShown_) {
        const float cx = ox + curX_ * s, cy = oy + curY_ * s;
        const u32 c = flagMode_ ? hex(0xF0503A) : (g_dark ? hex(0xFFFFFF) : hex(0x1A2530));
        g.rect(cx - 1, cy - 1, s + 2, 2.5f, c); g.rect(cx - 1, cy + s - 1.5f, s + 2, 2.5f, c);
        g.rect(cx - 1, cy - 1, 2.5f, s + 2, c); g.rect(cx + s - 1.5f, cy - 1, 2.5f, s + 2, c);
    }
    g.unclip();

    // Game over: a button to play again.
    if (board_.over()) {
        const bool won = board_.won();
        g.roundRect(kAgainX - 6, kAgainY - 28, kAgainW + 12, 26, 13, won ? fade(kGood, 0.92f) : fade(kDanger, 0.92f));
        g.text(won ? "Field cleared!" : "Boom! A mine.", 160, kAgainY - 24, 0.5f, kWhite, Align::Center);
        drawButton(g, kAgainX, kAgainY, kAgainW, kAgainH, "\uE000 Play again", pressed_ == 1, kAccentMines);
    }

    // Top bar.
    g.rect(0, 0, 320, kVY - 2, fade(kBgBottom0, 0.92f));
    g.rect(0, kVY - 2, 320, 1, inkA(0x20));
    back_.draw(g);
    char buf[24];
    g.roundRect(kCountX, kBarY, 58, kBarH, 8, ui(hex(0xFFFFFF, 0xE8)));
    drawMine(g, kCountX + 13, kBarY + kBarH * 0.5f, 18);
    snprintf(buf, sizeof buf, "%d", board_.minesLeft());
    g.text(buf, kCountX + 50, kBarY + 5, 0.52f, board_.minesLeft() < 0 ? kDanger : kInk, Align::Right);
    const char* modes[2] = {"Dig", "Flag"};
    drawSegmented(g, kSegX, kBarY, kSegW, kBarH, modes, 2, flagMode_ ? 1 : 0, flagMode_ ? hex(0xE5583F) : kAccentMines);
    g.roundRect(kTimeX, kBarY, 48, kBarH, 8, ui(hex(0xFFFFFF, 0xE8)));
    fmtTime(buf, sizeof buf, board_.seconds);
    g.text(buf, kTimeX + 24, kBarY + 5, 0.5f, kInk, Align::Center);
    drawChip(g, kNewX, kBarY, 44, kBarH, "New", false, pressed_ == 0, kAccentMines);
}

void MinesScene::drawMap(Gfx& g)
{
    const int w = board_.width(), h = board_.height();
    const float areaW = 250, areaH = 180;
    const float m = std::floor(std::min(areaW / w, areaH / h));
    const float mw = m * w, mh = m * h;
    const float x0 = 12 + std::floor((areaW - mw) * 0.5f), y0 = 30 + std::floor((areaH - mh) * 0.5f);
    g.setDepth(depth::kPanel);
    g.roundRect(x0 - 5, y0 - 5 + 2, mw + 10, mh + 10, 8, kShadow);
    g.roundRect(x0 - 5, y0 - 5, mw + 10, mh + 10, 8, g_dark ? hex(0x1C242C) : hex(0xC9BBA0));
    g.setDepth(depth::kContent);
    const bool big = m >= 14;
    const float ts = m * 0.028f;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const float px = x0 + x * m, py = y0 + y * m;
            if (board_.revealed(x, y) || (board_.lost() && board_.mine(x, y) && !board_.flagged(x, y))) {
                const bool boom = board_.lost() && x == board_.explodedX() && y == board_.explodedY();
                g.rect(px, py, m, m, boom ? kDanger : soil());
                if (board_.mine(x, y)) { drawMine(g, px + m * 0.5f, py + m * 0.5f, m); continue; }
                const int n = board_.adjacent(x, y);
                if (!n) continue;
                if (big) g.text(kDigits[n], px + m * 0.5f, py + (m - g.lineHeight(ts)) * 0.5f, ts, numberColor(n), Align::Center);
                else g.rect(px + m * 0.3f, py + m * 0.3f, m * 0.4f, m * 0.4f, numberColor(n));
            } else {
                g.rect(px, py, m, m, soilLine());
                g.rect(px + 0.5f, py + 0.5f, m - 1, m - 1, tileBottom());
                if (board_.flagged(x, y)) {
                    if (big) drawFlag(g, px, py, m);
                    else g.rect(px + m * 0.25f, py + m * 0.25f, m * 0.5f, m * 0.5f, hex(0xF0503A));
                }
            }
        }
    // The part shown on the touch screen.
    if (fieldW() > kVW || fieldH() > kVH) {
        const float k = m / cellPx();
        const float vx0 = std::max(0.0f, kVX - originX()), vy0 = std::max(0.0f, kVY - originY());
        const float vx1 = std::min(fieldW(), kVX + kVW - originX()), vy1 = std::min(fieldH(), kVY + kVH - originY());
        const float rx = x0 + vx0 * k, ry = y0 + vy0 * k, rw = (vx1 - vx0) * k, rh = (vy1 - vy0) * k;
        g.setDepth(depth::kHero);
        const u32 c = g_dark ? hex(0xFFFFFF, 0xE0) : hex(0x1A2530, 0xD0);
        g.rect(rx - 1, ry - 1, rw + 2, 2, c); g.rect(rx - 1, ry + rh - 1, rw + 2, 2, c);
        g.rect(rx - 1, ry - 1, 2, rh + 2, c); g.rect(rx + rw - 1, ry - 1, 2, rh + 2, c);
    }
}

void MinesScene::drawTop(Gfx& g)
{
    drawMap(g);
    // Right: the numbers.
    const float px = 272, pw = 116, cx = px + pw * 0.5f;
    g.setDepth(depth::kPanel);
    drawPanel(g, px, 28, pw, 184);
    g.setDepth(depth::kContent);
    const int s = board_.sizeId();
    g.text(s >= 0 ? mines::size(s).name : "Custom", cx, 34, 0.46f, kInkSoft, Align::Center);
    char buf[32];
    g.text("Mines left", cx, 56, 0.4f, kInkSoft, Align::Center);
    snprintf(buf, sizeof buf, "%d", board_.minesLeft());
    g.setDepth(depth::kHero);
    g.text(buf, cx, 68, 1.0f, board_.minesLeft() < 0 ? kDanger : kInk, Align::Center);
    g.setDepth(depth::kContent);
    g.text("Time", cx, 108, 0.4f, kInkSoft, Align::Center);
    fmtTime(buf, sizeof buf, board_.seconds);
    g.setDepth(depth::kHero);
    g.text(buf, cx, 120, 0.85f, board_.won() ? kGood : kInk, Align::Center);
    g.setDepth(depth::kContent);
    if (s >= 0) {
        if (best_[s] > 0) { fmtTime(buf, sizeof buf, best_[s]); }
        else snprintf(buf, sizeof buf, "\u2014");
        g.text("Best", px + 10, 158, 0.42f, kInkSoft);
        g.text(buf, px + pw - 10, 158, 0.42f, kInk, Align::Right);
        snprintf(buf, sizeof buf, "%d of %d", won_[s], played_[s]);
        g.text("Won", px + 10, 178, 0.42f, kInkSoft);
        g.text(buf, px + pw - 10, 178, 0.42f, kInk, Align::Right);
    }

    if (board_.over()) {
        const bool won = board_.won();
        const char* msg = won ? (newBest_ ? "Field cleared: a new best time!" : "Field cleared!") : "Boom! You dug up a mine.";
        g.setDepth(depth::kHero);
        g.text(msg, 200, 218, 0.5f, won ? kGood : kDanger, Align::Center);
    } else if (!board_.laid()) {
        g.text("Tap anywhere to start: the first dig is always safe", 200, 218, 0.44f, kInkSoft, Align::Center);
    } else {
        drawHints(g, "\uE006 Move  \uE000 Dig  \uE002 Flag  \uE003 Dig around  \uE005 Dig/Flag  SELECT New");
    }
}
