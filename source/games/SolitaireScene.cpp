#include "games/SolitaireScene.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "core/App.hpp"
#include "core/Clock.hpp"
#include "core/DebugOpen.hpp"
#include "core/Input.hpp"
#include "core/Json.hpp"
#include "core/Sound.hpp"
#include "core/Storage.hpp"
#include "games/CardArt.hpp"
#include "games/GameList.hpp"
#include "scenes/ActionSheetScene.hpp"
#include "scenes/DialogScene.hpp"
#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"

using namespace theme;
using namespace sol;

namespace {
const u32 kAccentSol = hex(0x1F8A5B);
const u32 kGold = hex(0xE0A11B);

// The table: seven columns of 42 px cards, 3 px apart.
constexpr float kCW = 42, kCH = 54, kX0 = 4, kPitch = 45;
constexpr float kTopY = 4, kTabY = 64, kTabMax = 212;   // the last card ends by kTabMax
constexpr float kFan = 12;                               // draw-3 waste fan
constexpr float kBarY = 216, kBarH = 22;
constexpr float kAnimDur = 0.16f;
constexpr float kAutoStep = 0.085f;
constexpr int kAutosave = 30;   // seconds of play between saves

enum Tool { ToolUndo, ToolFinish, ToolMenu, kTools };
struct Rect { float x, y, w, h; };
constexpr Rect kToolRect[kTools] = {{42, kBarY, 60, kBarH}, {120, kBarY, 80, kBarH}, {258, kBarY, 58, kBarH}};

float colX(int c) { return kX0 + c * kPitch; }

int colOf(int pile)
{
    if (pile == kStock) return 0;
    if (pile == kWaste) return 1;
    if (isFoundation(pile)) return 3 + pile - kFound0;
    return pile - kTab0;
}

// Spacing in a column: face-down and face-up steps, squeezed to fit.
void steps(int down, int up, float& ds, float& us)
{
    const float avail = kTabMax - kTabY - kCH;
    ds = 5;
    us = 15;
    auto need = [&] { return down * ds + std::max(0, up - 1) * us; };
    if (need() <= avail) return;
    // Face-down cards give way first: the face-up ones need their corners.
    ds = std::max(2.0f, (avail - std::max(0, up - 1) * us) / std::max(1, down));
    if (need() <= avail) return;
    ds = 2;
    us = (avail - down * ds) / std::max(1, up - 1);
}

std::string clockText(int seconds)
{
    char buf[24];
    if (seconds >= 3600) snprintf(buf, sizeof buf, "%d:%02d:%02d", seconds / 3600, seconds / 60 % 60, seconds % 60);
    else snprintf(buf, sizeof buf, "%d:%02d", seconds / 60, seconds % 60);
    return buf;
}

void toolButton(Gfx& g, const Rect& r, const char* label, bool pressed, bool enabled, u32 accent)
{
    const float lift = pressed ? 0.0f : 1.5f;
    const u32 face = enabled ? accent : lerp(accent, ui(hex(0xC8D2DC)), 0.65f);
    g.roundRect(r.x, r.y + 1.5f, r.w, r.h, r.h * 0.4f, kShadow);
    g.roundRectV(r.x, r.y + 1.5f - lift, r.w, r.h, r.h * 0.4f, pressed ? lerp(face, kInk, 0.15f) : lerp(face, kWhite, 0.2f),
                 pressed ? lerp(face, kInk, 0.25f) : face);
    g.text(label, r.x + r.w * 0.5f, r.y + 1.5f - lift + (r.h - g.lineHeight(0.45f)) * 0.5f, 0.45f,
           enabled ? kWhite : fade(kWhite, 0.8f), Align::Center);
}
} // namespace

SolitaireScene::SolitaireScene()
{
    back_.x = 4;
    back_.y = kBarY;
    back_.w = 34;
    back_.h = kBarH;
    if (debugDemo()) seedDemo();
    else load();
    layout(game_.state(), posX_, posY_);
    canAuto_ = canAutoFinish(game_.state());
    aptHook(&hook_, aptHookFn, this);
}

SolitaireScene::~SolitaireScene()
{
    aptUnhook(&hook_);
    save();
}

void SolitaireScene::aptHookFn(APT_HookType hook, void* param)
{
    if (hook != APTHOOK_ONSUSPEND && hook != APTHOOK_ONSLEEP && hook != APTHOOK_ONEXIT) return;
    auto* self = (SolitaireScene*)param;
    self->save();
    storage::flushFor(1500);
}

// ------------------------------------------------------------------ saving

void SolitaireScene::load()
{
    json::Ref root = json::load(games::savePath("solitaire"));
    bool ok = false;
    if (root) {
        drawPref_ = json::integer(root.get(), "draw", 1) == 3 ? 3 : 1;
        if (json_t* st = json_object_get(root.get(), "stats")) {
            stats_.played = (int)json::integer(st, "played");
            stats_.won = (int)json::integer(st, "won");
            stats_.bestTime = (int)json::integer(st, "bestTime");
            stats_.bestScore = (int)json::integer(st, "bestScore");
            stats_.streak = (int)json::integer(st, "streak");
            stats_.bestStreak = (int)json::integer(st, "bestStreak");
        }
        if (json::boolean(root.get(), "inProgress") && game_.load(json::str(root.get(), "game"))) {
            elapsed_ = json::real(root.get(), "time");
            counted_ = json::boolean(root.get(), "counted");
            ok = !won(game_.state());
        }
    }
    if (!ok) newGame(drawPref_);
}

void SolitaireScene::save()
{
    if (debugDemo()) return;
    const State& s = game_.state();
    json::Ref root(json_object());
    json::set(root.get(), "v", 1);
    json::set(root.get(), "draw", drawPref_);
    const bool inProgress = !wonThis_;
    json::set(root.get(), "inProgress", inProgress);
    if (inProgress) {
        json::set(root.get(), "game", game_.save());
        json::set(root.get(), "time", elapsed_);
        json::set(root.get(), "counted", counted_);
    }
    json_t* st = json_object();
    json::set(st, "played", stats_.played);
    json::set(st, "won", stats_.won);
    json::set(st, "bestTime", stats_.bestTime);
    json::set(st, "bestScore", stats_.bestScore);
    json::set(st, "streak", stats_.streak);
    json::set(st, "bestStreak", stats_.bestStreak);
    json_object_set_new(root.get(), "stats", st);

    // What the Games list shows.
    json_t* hub = json_object();
    char buf[64];
    if (inProgress && game_.started()) snprintf(buf, sizeof buf, "In progress, %d moves", s.moves);
    else if (stats_.played) snprintf(buf, sizeof buf, "Won %d of %d", stats_.won, stats_.played);
    else snprintf(buf, sizeof buf, "New");
    json::set(hub, "status", buf);
    json_t* lines = json_array();
    snprintf(buf, sizeof buf, "Won %d of %d games", stats_.won, stats_.played);
    json_array_append_new(lines, json_string(buf));
    if (stats_.bestTime) json_array_append_new(lines, json_string(("Best time " + clockText(stats_.bestTime)).c_str()));
    if (stats_.bestScore) {
        snprintf(buf, sizeof buf, "Best score %d", stats_.bestScore);
        json_array_append_new(lines, json_string(buf));
    }
    if (inProgress && game_.started()) {
        snprintf(buf, sizeof buf, "Game in progress: %s, %d moves", clockText((int)elapsed_).c_str(), s.moves);
        json_array_append_new(lines, json_string(buf));
    }
    json_object_set_new(hub, "lines", lines);
    json_object_set_new(root.get(), "hub", hub);
    json::save(games::savePath("solitaire"), root.get());
    dirty_ = false;
    sinceSave_ = 0;
}

bool SolitaireScene::hasGameInProgress()
{
    json::Ref root = json::load(games::savePath("solitaire"));
    return root && json::boolean(root.get(), "inProgress") && json::boolean(root.get(), "counted");
}

void SolitaireScene::newGame(int draw)
{
    // A game left unfinished counts as lost.
    if (counted_ && !wonThis_) stats_.streak = 0;
    drawPref_ = draw;
    const u32 seed = (u32)(rtc::nowMs() * 2654435761u) ^ (u32)svcGetSystemTick();
    game_.newGame(seed, draw);
    elapsed_ = 0;
    counted_ = false;
    wonThis_ = false;
    finalScore_ = 0;
    autoRunning_ = false;
    canAuto_ = false;
    heldPile_ = -1;
    dragging_ = false;
    pickPile_ = -1;
    lastCard_ = -1;
    winTime_ = 0;
    for (Spark& s : sparks_) s.life = 0;
    // Deal: every card flies from the stock.
    for (int c = 0; c < kCards; c++) {
        fromX_[c] = colX(0);
        fromY_[c] = kTopY;
        moving_[c] = true;
    }
    layout(game_.state(), posX_, posY_);
    animT_ = -0.15f;   // a touch slower than a move
    dirty_ = true;
}

void SolitaireScene::askNewGame(App& app, int draw)
{
    if (!game_.started() || wonThis_) {
        newGame(draw);
        sound::play(Sfx::Open);
        save();
        return;
    }
    app.push(std::make_unique<DialogScene>("Deal a new game?", "This game will count as a loss.", "Deal", "Cancel",
                                           [this, draw](App&, bool ok) {
                                               if (!ok) return;
                                               newGame(draw);
                                               save();
                                           }));
}

void SolitaireScene::menu(App& app)
{
    std::vector<std::string> opts;
    std::vector<int> ids;
    auto add = [&](const char* label, int id) { opts.push_back(label); ids.push_back(id); };
    add("New game", 0);
    add(drawPref_ == 1 ? "Turn 3 cards (new game)" : "Turn 1 card (new game)", 1);
    if (canAuto_ && !wonThis_) add("Finish the game", 2);
    if (stats_.played) add("!Reset statistics", 3);
    app.push(std::make_unique<ActionSheetScene>("Solitaire", opts, [this, ids](App& app, int choice) {
        if (choice < 0) return;
        switch (ids[choice]) {
        case 0: askNewGame(app, drawPref_); break;
        case 1: askNewGame(app, drawPref_ == 1 ? 3 : 1); break;
        case 2: autoRunning_ = true; break;
        case 3:
            app.push(std::make_unique<DialogScene>(
                "Reset statistics?", "Games won and played, best time and best score go back to zero.", "Reset",
                "Cancel",
                [this](App& app, bool ok) {
                    if (!ok) return;
                    stats_ = Stats{};
                    counted_ = false;
                    save();
                    app.toast("Statistics reset");
                },
                true));
            break;
        }
    }));
}

// A game part way through with a few runs built (screenshots).
void SolitaireScene::seedDemo()
{
    stats_ = Stats{14, 6, 263, 4810, 2, 3};
    for (u32 seed = 1; seed < 400; seed++) {
        game_.newGame(seed * 7919u, 1);
        for (int step = 0; step < 300; step++) {
            bool moved = false;
            const State& s = game_.state();
            for (int from = kWaste; from < kPiles && !moved; from++) {
                const Pile& p = s.p[from];
                if (!p.n || isFoundation(from)) continue;
                if (rankOf(p.top()) < 2) {
                    const int f = foundationFor(s, p.top());
                    if (f >= 0) moved = game_.move(from, p.n - 1, f);
                }
            }
            for (int from = kTab0; from < kPiles && !moved; from++) {
                const Pile& p = s.p[from];
                if (!p.n || p.down == 0) continue;
                const int t = bestTarget(s, from, p.down);
                if (t >= 0 && isTableau(t)) moved = game_.move(from, p.down, t);
            }
            if (!moved && s.p[kWaste].n) {
                const int t = bestTarget(s, kWaste, s.p[kWaste].n - 1);
                if (t >= 0 && isTableau(t)) moved = game_.move(kWaste, s.p[kWaste].n - 1, t);
            }
            if (!moved && (s.moves > 70 || !game_.draw())) break;
        }
        const State& s = game_.state();
        int longest = 0, downs = 0;
        for (int t = kTab0; t < kPiles; t++) {
            longest = std::max(longest, s.p[t].n - s.p[t].down);
            downs += s.p[t].down;
        }
        if (longest >= 4 && downs >= 6 && foundationCards(s) >= 3 && foundationCards(s) < 20) break;
    }
    elapsed_ = 134;
    counted_ = true;
    if (debugFlag("/won")) {
        // The end of a game: everything up, the sparks going.
        State s;
        s.draw = 1;
        s.score = 512;
        s.moves = 131;
        for (int c = 0; c < kCards; c++) s.p[kFound0 + c / 13].c[s.p[kFound0 + c / 13].n++] = (uint8_t)c;
        game_.load("solitaire 1\n1\n" + encode(s) + "\n");
        layout(game_.state(), posX_, posY_);
        wonThis_ = true;
        finalScore_ = 3210;
        winTime_ = 1.2f;
        for (int i = 0; i < kSparks; i++) {
            Spark& p = sparks_[i];
            p.x = 30 + (float)fx_.below(260);
            p.y = 20 + (float)fx_.below(160);
            p.vx = 0;
            p.vy = 0;
            p.life = 0.5f + fx_.below(100) / 100.0f;
            p.suit = (u8)(i % 4);
            const u32 cols[4] = {kGold, hex(0xE5484D), kAccentSol, hex(0x3E8EDE)};
            p.color = cols[i % 4];
        }
        return;
    }
    // A run picked up with the buttons, the cursor on a column.
    cursorOn_ = true;
    for (int t = kTab0; t < kPiles; t++) {
        const Pile& p = game_.state().p[t];
        if (p.n - p.down >= 2) {
            heldPile_ = t;
            heldIdx_ = p.down;
            cursorPile_ = t;
            cursorIdx_ = p.down;
            lastCard_ = p.c[p.down];
            break;
        }
    }
    canAuto_ = canAutoFinish(game_.state());
}

// ------------------------------------------------------------------ changes

void SolitaireScene::beginChange()
{
    // Where every card is drawn right now (mid-animation included).
    const float t = std::clamp(animT_ / kAnimDur, 0.0f, 1.0f), e = 1 - (1 - t) * (1 - t);
    for (int c = 0; c < kCards; c++) {
        if (moving_[c] && t < 1) {
            fromX_[c] = fromX_[c] + (posX_[c] - fromX_[c]) * e;
            fromY_[c] = fromY_[c] + (posY_[c] - fromY_[c]) * e;
        } else {
            fromX_[c] = posX_[c];
            fromY_[c] = posY_[c];
        }
    }
}

void SolitaireScene::endChange(bool playerMove)
{
    layout(game_.state(), posX_, posY_);
    for (int c = 0; c < kCards; c++)
        moving_[c] = std::fabs(fromX_[c] - posX_[c]) > 0.5f || std::fabs(fromY_[c] - posY_[c]) > 0.5f;
    animT_ = 0;
    afterChange(playerMove);
}

bool SolitaireScene::tryMove(int from, int index, int to)
{
    beginChange();
    if (dragging_) {   // the dragged cards start from where they were dropped
        for (int k = index; k < game_.state().p[from].n; k++) {
            const int c = game_.state().p[from].c[k];
            fromX_[c] = dragX_;
            fromY_[c] = dragY_ + (k - index) * 15;
        }
    }
    if (!game_.move(from, index, to)) return false;
    sound::play(Sfx::Tap);
    endChange(true);
    return true;
}

bool SolitaireScene::tryDraw()
{
    beginChange();
    if (!game_.draw()) return false;
    sound::play(Sfx::Tap);
    endChange(true);
    return true;
}

bool SolitaireScene::tryUndo()
{
    if (wonThis_) return false;
    beginChange();
    if (!game_.undo()) return false;
    sound::play(Sfx::Close);
    autoRunning_ = false;
    endChange(false);
    return true;
}

void SolitaireScene::autoMove(int pile, int index)
{
    const int to = bestTarget(game_.state(), pile, index);
    if (to < 0 || !tryMove(pile, index, to)) sound::play(Sfx::Error);
}

void SolitaireScene::afterChange(bool playerMove)
{
    dirty_ = true;
    if (!counted_ && game_.started()) {
        counted_ = true;
        stats_.played++;
    }
    canAuto_ = canAutoFinish(game_.state());
    // Every card face up and the rest plays itself: do it (not after an
    // undo, which would put the cards straight back).
    if (canAuto_ && playerMove) autoRunning_ = true;
    clampCursor();
    checkWin();
}

void SolitaireScene::checkWin()
{
    if (wonThis_ || !won(game_.state())) return;
    wonThis_ = true;
    autoRunning_ = false;
    canAuto_ = false;
    heldPile_ = -1;
    const int secs = std::max(1, (int)elapsed_);
    finalScore_ = game_.state().score + timeBonus(secs);
    stats_.won++;
    stats_.streak++;
    stats_.bestStreak = std::max(stats_.bestStreak, stats_.streak);
    if (!stats_.bestTime || secs < stats_.bestTime) stats_.bestTime = secs;
    stats_.bestScore = std::max(stats_.bestScore, finalScore_);
    winTime_ = 0;
    sound::play(Sfx::Success);
    save();
}

// ------------------------------------------------------------------ layout

void SolitaireScene::layout(const State& s, float* xs, float* ys) const
{
    const Pile& st = s.p[kStock];
    for (int k = 0; k < st.n; k++) { xs[st.c[k]] = colX(0); ys[st.c[k]] = kTopY; }
    const Pile& w = s.p[kWaste];
    const int fanFrom = s.draw == 3 ? std::max(0, w.n - 3) : w.n;
    for (int k = 0; k < w.n; k++) {
        xs[w.c[k]] = colX(1) + (k >= fanFrom ? (k - fanFrom) * kFan : 0);
        ys[w.c[k]] = kTopY;
    }
    for (int f = 0; f < 4; f++) {
        const Pile& p = s.p[kFound0 + f];
        for (int k = 0; k < p.n; k++) { xs[p.c[k]] = colX(3 + f); ys[p.c[k]] = kTopY; }
    }
    for (int col = 0; col < 7; col++) {
        const Pile& p = s.p[kTab0 + col];
        float ds, us;
        steps(p.down, p.n - p.down, ds, us);
        for (int k = 0; k < p.n; k++) {
            xs[p.c[k]] = colX(col);
            ys[p.c[k]] = kTabY + std::min<int>(k, p.down) * ds + std::max(0, k - p.down) * us;
        }
    }
}

void SolitaireScene::pileRect(int pile, float& x, float& y, float& w, float& h) const
{
    const State& s = game_.state();
    w = kCW;
    h = kCH;
    y = kTopY;
    x = colX(colOf(pile));
    if (pile == kWaste && s.p[kWaste].n) x = posX_[s.p[kWaste].top()];
    if (isTableau(pile)) {
        const Pile& p = s.p[pile];
        y = kTabY;
        if (p.n) h = posY_[p.top()] + kCH - kTabY;
    }
}

// The card (pile, index) under a point; index -1 for an empty pile's place.
bool SolitaireScene::hitCard(int x, int y, int& pile, int& index) const
{
    const State& s = game_.state();
    const int col = (int)((x - kX0 + 1.5f) / kPitch);
    if (col < 0 || col > 6) return false;
    if (y < kTopY + kCH + 3) {
        if (y < kTopY - 3) return false;
        if (col == 0) { pile = kStock; index = s.p[kStock].n - 1; return true; }
        if (col <= 2) {
            const Pile& w = s.p[kWaste];
            if (!w.n) return false;
            const float wx = posX_[w.top()];
            if (x < wx - 2 || x > wx + kCW + 2) return false;
            pile = kWaste;
            index = w.n - 1;
            return true;
        }
        pile = kFound0 + col - 3;
        index = s.p[pile].n - 1;
        return true;
    }
    if (y < kTabY - 3) return false;
    pile = kTab0 + col;
    const Pile& p = s.p[pile];
    index = -1;
    for (int k = p.n - 1; k >= 0; k--)
        if (y >= posY_[p.c[k]] - (k == p.n - 1 ? 3 : 0)) {
            if (k == p.n - 1 && y > posY_[p.c[k]] + kCH + 6) return true;   // below the column
            index = k;
            break;
        }
    return true;
}

// Where cards dropped with their top card's middle at (cx, cy) go.
int SolitaireScene::dropTarget(float cx, float cy) const
{
    const int col = std::clamp((int)std::floor((cx - kX0 - kCW * 0.5f) / kPitch + 0.5f), 0, 6);
    if (cy < kTabY - 2) return col >= 3 ? kFound0 + col - 3 : -1;
    return kTab0 + col;
}

int SolitaireScene::selectedCard() const
{
    const State& s = game_.state();
    if (dragging_ && pickPile_ >= 0) return s.p[pickPile_].c[pickIndex_];
    if (heldPile_ >= 0 && heldIdx_ < s.p[heldPile_].n) return s.p[heldPile_].c[heldIdx_];
    if (cursorOn_ && cursorIdx_ >= 0 && cursorIdx_ < s.p[cursorPile_].n && cursorPile_ != kStock &&
        s.p[cursorPile_].faceUp(cursorIdx_))
        return s.p[cursorPile_].c[cursorIdx_];
    if (lastCard_ >= 0) {   // still face up somewhere
        for (int i = kWaste; i < kPiles; i++) {
            const Pile& p = s.p[i];
            for (int k = p.down; k < p.n; k++)
                if (p.c[k] == lastCard_) return lastCard_;
        }
    }
    return -1;
}

// ------------------------------------------------------------------ input

void SolitaireScene::update(App& app, const Input& in, float dt)
{
    animT_ += dt;
    if (!wonThis_ && game_.started()) elapsed_ += dt;
    sinceSave_ += dt;
    if (dirty_ && sinceSave_ > kAutosave) save();

    if (wonThis_) {
        winTime_ += dt;
        // Bursts of suit sparks for the first few seconds.
        burst_ -= dt;
        if (winTime_ < 4.5f && burst_ <= 0) {
            burst_ = 0.45f;
            const float bx = 40 + (float)fx_.below(240), by = 30 + (float)fx_.below(110);
            const u32 cols[4] = {kGold, hex(0xE5484D), kAccentSol, hex(0x3E8EDE)};
            const u32 col = cols[fx_.below(4)];
            int made = 0;
            for (Spark& p : sparks_) {
                if (p.life > 0) continue;
                const float a = made * 0.5236f + fx_.below(30) / 100.0f, sp = 60 + fx_.below(50);
                p = {bx, by, std::cos(a) * sp, std::sin(a) * sp - 30, 1.4f, (u8)fx_.below(4), col};
                if (++made == 12) break;
            }
        }
        for (Spark& p : sparks_) {
            if (p.life <= 0) continue;
            p.life -= dt;
            p.vy += 90 * dt;
            p.x += p.vx * dt;
            p.y += p.vy * dt;
        }
    }

    // Auto-finish plays a card at a time.
    if (autoRunning_ && !wonThis_) {
        autoTimer_ -= dt;
        if (autoTimer_ <= 0) {
            autoTimer_ = kAutoStep;
            beginChange();
            if (game_.autoStep()) {
                endChange(false);
                if (foundationCards(game_.state()) % 4 == 0) sound::play(Sfx::Tap);   // a soft patter, not 52 clicks
            } else {
                autoRunning_ = false;
            }
        }
    }

    // Toolbar
    pressed_ = -1;
    for (int t = 0; t < kTools; t++)
        if (in.holdingIn(kToolRect[t].x, kToolRect[t].y, kToolRect[t].w, kToolRect[t].h)) pressed_ = t;
    const bool backTap = back_.update(in);
    if (backTap || (in.pressed(KEY_B) && heldPile_ < 0 && !dragging_)) {
        save();   // now, so the Games list shows it
        sound::play(Sfx::Close);
        app.pop();
        return;
    }
    auto tool = [&](int t) {
        return in.tappedIn(kToolRect[t].x, kToolRect[t].y, kToolRect[t].w, kToolRect[t].h);
    };
    if (tool(ToolMenu) || in.pressed(KEY_SELECT)) {
        sound::play(Sfx::Open);
        autoRunning_ = false;
        menu(app);
        return;
    }
    if (wonThis_) {
        if (in.pressed(KEY_A) || in.pressed(KEY_X) || in.pressed(KEY_Y) || tool(ToolFinish) ||
            (in.tap && in.y < kBarY && winTime_ > 0.6f)) {
            newGame(drawPref_);
            sound::play(Sfx::Open);
            save();
        }
        return;
    }
    if (tool(ToolUndo) || in.pressed(KEY_L)) {
        if (!tryUndo()) sound::play(Sfx::Error);
        return;
    }
    if (canAuto_ && (tool(ToolFinish) || in.pressed(KEY_R))) {
        autoRunning_ = true;
        return;
    }
    if (autoRunning_ && (in.touchDown || in.down)) autoRunning_ = false;   // any input stops it

    updateTouch(app, in);
    updateKeys(app, in);
}

void SolitaireScene::updateTouch(App&, const Input& in)
{
    const State& s = game_.state();
    if (in.touchDown) {
        cursorOn_ = false;
        heldPile_ = -1;
        pickPile_ = -1;
        dragging_ = false;
        int pile, index;
        if (in.y < kBarY - 2 && hitCard(in.x, in.y, pile, index)) {
            pickPile_ = pile;
            pickIndex_ = index;
            if (index >= 0 && pile != kStock && s.p[pile].faceUp(index)) lastCard_ = s.p[pile].c[index];
        }
    }
    if (pickPile_ < 0) return;

    // Start dragging once the stylus moves, if the cards can go as a unit.
    if (in.touching && in.dragged && !dragging_ && pickIndex_ >= 0 && isRun(s, pickPile_, pickIndex_)) {
        dragging_ = true;
        const int c = s.p[pickPile_].c[pickIndex_];
        grabDX_ = in.startX - posX_[c];
        grabDY_ = in.startY - posY_[c];
    }
    if (dragging_) {
        dragX_ = in.x - grabDX_;
        dragY_ = in.y - grabDY_;
        dropPile_ = dropTarget(dragX_ + kCW * 0.5f, dragY_ + kCH * 0.5f);
        if (dropPile_ >= 0 && !canMove(s, pickPile_, pickIndex_, dropPile_)) {
            // Under the stylus instead?
            const int alt = dropTarget((float)in.x, (float)in.y);
            dropPile_ = alt >= 0 && canMove(s, pickPile_, pickIndex_, alt) ? alt : -1;
        }
        if (in.touchUp) {
            if (dropPile_ < 0 || !tryMove(pickPile_, pickIndex_, dropPile_)) {
                // Back to where it came from.
                beginChange();
                for (int k = pickIndex_; k < s.p[pickPile_].n; k++) {
                    const int c = s.p[pickPile_].c[k];
                    fromX_[c] = dragX_;
                    fromY_[c] = dragY_ + (k - pickIndex_) * 15;
                }
                endChange(false);
                if (dropPile_ < 0 && std::abs(in.x - in.startX) + std::abs(in.y - in.startY) > 30) sound::play(Sfx::Error);
            }
            dragging_ = false;
            pickPile_ = -1;
        }
        return;
    }

    if (in.longPress && pickIndex_ >= 0 && pickIndex_ == s.p[pickPile_].n - 1 && pickPile_ != kStock &&
        !isFoundation(pickPile_)) {
        in.consumeLongPress();
        const int f = foundationFor(s, s.p[pickPile_].top());
        if (f < 0 || !tryMove(pickPile_, pickIndex_, f)) sound::play(Sfx::Error);
        pickPile_ = -1;
        return;
    }
    if (in.tap) {
        const int pile = pickPile_, index = pickIndex_;
        pickPile_ = -1;
        int p2, i2;
        if (!hitCard(in.x, in.y, p2, i2) || p2 != pile) return;
        if (pile == kStock) {
            if (!tryDraw()) sound::play(Sfx::Error);
            return;
        }
        if (index < 0) return;
        if (!s.p[pile].faceUp(index)) return;
        // A tap inside a column picks the run from there; one that isn't a
        // run (can't happen in a valid game) does nothing.
        autoMove(pile, index);
    }
    if (in.touchUp) pickPile_ = -1;
}

void SolitaireScene::clampCursor()
{
    const State& s = game_.state();
    if (heldPile_ >= 0 && !isRun(s, heldPile_, heldIdx_)) heldPile_ = -1;
    const Pile& p = s.p[cursorPile_];
    if (isTableau(cursorPile_)) cursorIdx_ = p.n ? std::clamp(cursorIdx_, (int)p.down, p.n - 1) : -1;
    else cursorIdx_ = p.n - 1;
}

void SolitaireScene::moveCursor(int dx, int dy)
{
    const State& s = game_.state();
    const bool tab = isTableau(cursorPile_);
    int col = colOf(cursorPile_);
    if (dx) {
        if (tab) {
            col = (col + dx + 7) % 7;
            cursorPile_ = kTab0 + col;
            cursorIdx_ = s.p[cursorPile_].n - 1;
        } else {
            static const int order[6] = {kStock, kWaste, kFound0, kFound0 + 1, kFound0 + 2, kFound0 + 3};
            int i = 0;
            while (order[i] != cursorPile_) i++;
            cursorPile_ = order[(i + dx + 6) % 6];
        }
    } else if (dy < 0) {
        if (tab && cursorIdx_ > s.p[cursorPile_].down) cursorIdx_--;
        else if (tab) cursorPile_ = col == 0 ? kStock : col <= 2 ? kWaste : kFound0 + col - 3;
    } else if (dy > 0) {
        if (!tab) {
            cursorPile_ = kTab0 + col;
            cursorIdx_ = s.p[cursorPile_].n - 1;
        } else if (cursorIdx_ < s.p[cursorPile_].n - 1) {
            cursorIdx_++;
        }
    }
    clampCursor();
}

void SolitaireScene::updateKeys(App&, const Input& in)
{
    const State& s = game_.state();
    const u32 dirs = KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT;
    if (in.repeated(dirs)) {
        if (!cursorOn_) {
            cursorOn_ = true;
            clampCursor();
        } else {
            moveCursor(in.repeated(KEY_LEFT) ? -1 : in.repeated(KEY_RIGHT) ? 1 : 0,
                       in.repeated(KEY_UP) ? -1 : in.repeated(KEY_DOWN) ? 1 : 0);
        }
        sound::play(Sfx::Tap);
    }
    if (in.pressed(KEY_Y)) {
        if (!tryDraw()) sound::play(Sfx::Error);
        return;
    }
    if (in.pressed(KEY_B) && heldPile_ >= 0) {
        heldPile_ = -1;
        sound::play(Sfx::Close);
        return;
    }
    if (in.pressed(KEY_A)) {
        if (!cursorOn_) {
            cursorOn_ = true;
            clampCursor();
            return;
        }
        if (heldPile_ < 0) {
            if (cursorPile_ == kStock) {
                if (!tryDraw()) sound::play(Sfx::Error);
            } else if (cursorIdx_ >= 0 && isRun(s, cursorPile_, cursorIdx_)) {
                heldPile_ = cursorPile_;
                heldIdx_ = cursorIdx_;
                lastCard_ = s.p[heldPile_].c[heldIdx_];
                sound::play(Sfx::Toggle);
            } else {
                sound::play(Sfx::Error);
            }
        } else if (heldPile_ == cursorPile_) {
            heldPile_ = -1;
            sound::play(Sfx::Close);
        } else {
            const int from = heldPile_, idx = heldIdx_, to = cursorPile_;
            if (tryMove(from, idx, to)) {
                heldPile_ = -1;
                cursorIdx_ = game_.state().p[to].n - 1;
                clampCursor();
            } else {
                sound::play(Sfx::Error);
            }
        }
        return;
    }
    if (in.pressed(KEY_X)) {
        int pile = heldPile_ >= 0 ? heldPile_ : cursorPile_;
        int idx = heldPile_ >= 0 ? heldIdx_ : cursorIdx_;
        if (!cursorOn_ && heldPile_ < 0) {   // no cursor: the waste's top card
            pile = kWaste;
            idx = s.p[kWaste].n - 1;
        }
        heldPile_ = -1;
        if (pile == kStock || idx < 0) sound::play(Sfx::Error);
        else autoMove(pile, idx);
    }
}

// ------------------------------------------------------------------ drawing

void SolitaireScene::drawTable(Gfx& g)
{
    const State& s = game_.state();
    const float t = std::clamp(animT_ / kAnimDur, 0.0f, 1.0f), e = 1 - (1 - t) * (1 - t);
    const bool animating = t < 1;
    const bool dragRun = dragging_ && pickPile_ >= 0;

    // Empty places.
    for (int i = 0; i < 6; i++) {
        const int pile = i == 0 ? kStock : i == 1 ? kWaste : kFound0 + i - 2;
        if (pile == kWaste) continue;
        const float x = colX(colOf(pile));
        cards::slot(g, x, kTopY, kCW, kCH);
        if (isFoundation(pile)) g.text("A", x + kCW * 0.5f, kTopY + (kCH - g.lineHeight(0.7f)) * 0.5f, 0.7f, inkA(0x30), Align::Center);
    }
    if (!s.p[kStock].n && s.p[kWaste].n)   // tap to turn the waste over
        g.ring(colX(0) + kCW * 0.5f, kTopY + kCH * 0.5f, 8, 11, inkA(0x40), 20);
    for (int col = 0; col < 7; col++) cards::slot(g, colX(col), kTabY, kCW, kCH);

    // Drop target while dragging.
    if (dragRun && dropPile_ >= 0) {
        float x, y, w, h;
        pileRect(dropPile_, x, y, w, h);
        g.roundRect(x - 2, y - 2, w + 4, h + 4, 5, fade(kGold, 0.85f));
    }

    auto drawPile = [&](int pile, int from, int pass) {
        const Pile& p = s.p[pile];
        for (int k = from; k < p.n; k++) {
            const int c = p.c[k];
            const bool dragged = dragRun && pile == pickPile_ && k >= pickIndex_;
            const bool moving = animating && moving_[c];
            if (dragged || (pass == 0) == moving) continue;
            float x = posX_[c], y = posY_[c];
            if (moving) {
                x = fromX_[c] + (x - fromX_[c]) * e;
                y = fromY_[c] + (y - fromY_[c]) * e;
            }
            const bool held = heldPile_ == pile && k >= heldIdx_;
            if (held) y -= 4;
            const bool up = pile != kStock && p.faceUp(k);
            // How much of it shows (covered cards skip their middle).
            float shown = kCH;
            if (isTableau(pile) && k + 1 < p.n && !moving) shown = posY_[p.c[k + 1]] - posY_[c];
            if (up) cards::face(g, c, x, y, kCW, kCH, shown);
            else cards::back(g, x, y, kCW, kCH, shown, kAccentSol);
            if (held && k == heldIdx_) g.roundRect(x - 1, y - 1, kCW + 2, 3, 1.5f, kGold);
        }
    };
    for (int pass = 0; pass < 2; pass++) {
        // Under a moving card the next card down must show: two of the
        // stock and foundations, the waste's fan and the one under it.
        drawPile(kStock, std::max(0, s.p[kStock].n - (pass ? kCards : 2)), pass);
        drawPile(kWaste, std::max(0, s.p[kWaste].n - (pass ? kCards : 4)), pass);
        for (int f = 0; f < 4; f++) drawPile(kFound0 + f, std::max(0, s.p[kFound0 + f].n - (pass ? kCards : 2)), pass);
        for (int col = 0; col < 7; col++) drawPile(kTab0 + col, 0, pass);
    }
    // Stock depth: a couple of edges under the top card.
    if (s.p[kStock].n > 1) {
        char buf[8];
        snprintf(buf, sizeof buf, "%d", s.p[kStock].n);
        g.text(buf, colX(0) + kCW - 4, kTopY + kCH - g.lineHeight(0.36f) - 1, 0.36f, fade(kWhite, 0.85f), Align::Right);
    }

    // The buttons' cursor.
    if (cursorOn_ && !dragging_) {
        float x, y, w, h;
        pileRect(cursorPile_, x, y, w, h);
        const Pile& p = s.p[cursorPile_];
        if (isTableau(cursorPile_) && p.n && cursorIdx_ >= 0) {
            y = posY_[p.c[cursorIdx_]];
            h = posY_[p.top()] + kCH - y;
            if (heldPile_ == cursorPile_ && cursorIdx_ >= heldIdx_) y -= 4;
        }
        const u32 c = heldPile_ >= 0 ? kGold : kAccent;
        const float th = 2.5f;
        g.rect(x - 3, y - 3, w + 6, th, c);
        g.rect(x - 3, y + h + 3 - th, w + 6, th, c);
        g.rect(x - 3, y - 3, th, h + 6, c);
        g.rect(x + w + 3 - th, y - 3, th, h + 6, c);
    }

    // The dragged cards, lifted.
    if (dragRun) {
        const Pile& p = s.p[pickPile_];
        for (int k = pickIndex_; k < p.n; k++) {
            const float x = dragX_, y = dragY_ + (k - pickIndex_) * 15;
            if (k == pickIndex_) g.roundRect(x + 2, y + 4, kCW, (p.n - pickIndex_ - 1) * 15 + kCH, 4, kShadow);
            cards::face(g, p.c[k], x, y, kCW, kCH, k + 1 < p.n ? 15 : kCH);
        }
    }
}

void SolitaireScene::drawSparks(Gfx& g)
{
    for (const Spark& p : sparks_) {
        if (p.life <= 0) continue;
        cards::suit(g, p.suit, p.x, p.y, 11, fade(p.color, std::min(1.0f, p.life * 1.5f)));
    }
}

void SolitaireScene::drawToolbar(Gfx& g)
{
    back_.draw(g);
    toolButton(g, kToolRect[ToolUndo], "Undo", pressed_ == ToolUndo, game_.undoCount() > 0 && !wonThis_, kInkSoft);
    if (wonThis_) toolButton(g, kToolRect[ToolFinish], "Deal again", pressed_ == ToolFinish, true, kAccentSol);
    else if (canAuto_ && !autoRunning_) toolButton(g, kToolRect[ToolFinish], "Finish", pressed_ == ToolFinish, true, kGood);
    else {
        char buf[48];
        snprintf(buf, sizeof buf, "%s  ·  %d", clockText((int)elapsed_).c_str(), game_.state().moves);
        g.text(buf, 160 + 20, kBarY + (kBarH - g.lineHeight(0.42f)) * 0.5f + 1, 0.42f, kInkSoft, Align::Center);
    }
    toolButton(g, kToolRect[ToolMenu], "Menu", pressed_ == ToolMenu, true, kAccentSol);
}

void SolitaireScene::drawBottom(Gfx& g)
{
    drawTable(g);
    if (wonThis_) {
        const float a = std::min(1.0f, winTime_ / 0.4f);
        g.roundRect(60, 74, 200, 74, 14, fade(ui(hex(0xFFFFFF, 0xF0)), a));
        g.text("Solved!", 160, 82, 0.9f, fade(kAccentSol, a), Align::Center);
        g.text("Tap or press \uE000 to deal again", 160, 120, 0.42f, fade(kInkSoft, a), Align::Center);
        drawSparks(g);
    }
    drawToolbar(g);
}

void SolitaireScene::drawTop(Gfx& g)
{
    const State& s = game_.state();
    g.setDepth(depth::kPanel);
    drawPanel(g, 14, 28, 372, 186);
    g.setDepth(depth::kContent);

    // Left: the clock, moves and score.
    char buf[64];
    if (wonThis_) {
        g.setDepth(depth::kHero);
        g.text("Solved!", 30, 36, 1.3f, kAccentSol);
        g.setDepth(depth::kContent);
        snprintf(buf, sizeof buf, "Score %d", finalScore_);
        g.text(buf, 32, 84, 0.62f, kInk);
        snprintf(buf, sizeof buf, "%s  ·  %d moves  ·  time bonus %d", clockText((int)elapsed_).c_str(), s.moves,
                 finalScore_ - s.score);
        g.text(buf, 32, 108, 0.45f, kInkSoft);
    } else {
        g.setDepth(depth::kHero);
        g.text(clockText((int)elapsed_).c_str(), 30, 32, 1.5f, game_.started() ? kInk : kInkSoft);
        g.setDepth(depth::kContent);
        const struct { const char* label; int value; } row[3] = {{"Moves", s.moves}, {"Score", s.score}, {"Cards up", foundationCards(s)}};
        for (int i = 0; i < 3; i++) {
            const float x = 32 + i * 78;
            g.text(row[i].label, x, 86, 0.4f, kInkSoft);
            snprintf(buf, sizeof buf, "%d", row[i].value);
            g.text(buf, x, 100, 0.62f, kInk);
        }
    }

    // Statistics.
    g.rect(32, 132, 222, 1, inkA(0x20));
    snprintf(buf, sizeof buf, "Turn %d  ·  %s", s.draw, s.passes ? (std::to_string(s.passes) + (s.passes == 1 ? " pass" : " passes")).c_str() : "first pass");
    g.text(buf, 32, 138, 0.42f, kInkSoft);
    const int pct = stats_.played ? stats_.won * 100 / stats_.played : 0;
    struct Stat { const char* label; std::string value; } st[4] = {
        {"Won", std::to_string(stats_.won) + " of " + std::to_string(stats_.played) + (stats_.played ? "  (" + std::to_string(pct) + "%)" : "")},
        {"Best time", stats_.bestTime ? clockText(stats_.bestTime) : "-"},
        {"Best score", stats_.bestScore ? std::to_string(stats_.bestScore) : "-"},
        {"Streak", std::to_string(stats_.streak) + " (best " + std::to_string(stats_.bestStreak) + ")"},
    };
    for (int i = 0; i < 4; i++) {
        const float y = 156 + i * 14;
        g.text(st[i].label, 32, y, 0.4f, kInkSoft);
        g.text(st[i].value.c_str(), 254, y, 0.4f, kInk, Align::Right);
    }

    // Right: the card in hand (or last touched), big.
    const float cx = 274, cy = 40, cw = 96, ch = 128;
    const int card = selectedCard();
    if (card >= 0) {
        g.setDepth(depth::kHero);
        g.roundRect(cx + 2, cy + 4, cw, ch, 8, kShadow);
        cards::face(g, card, cx, cy, cw, ch, ch);
        g.setDepth(depth::kContent);
    } else {
        // The foundations' progress: a suit and how far it's built.
        for (int su = 0; su < 4; su++) {
            int built = 0;
            for (int f = kFound0; f < kFound0 + 4; f++)
                if (s.p[f].n && suitOf(s.p[f].c[0]) == su) built = s.p[f].n;
            const float y = cy + 8 + su * 32;
            cards::suit(g, su, cx + 14, y + 10, 18, isRed(su * 13) ? cards::kRed : kInk);
            g.roundRect(cx + 30, y + 6, 62, 8, 4, inkA(0x18));
            if (built) g.roundRect(cx + 30, y + 6, std::max(8.0f, 62.0f * built / 13), 8, 4, kAccentSol);
        }
    }

    // Controls.
    float x = 22;
    const float y = 220, sc = 0.42f;
    x += drawPrompt(g, x, y, "\uE006", "Move", kInkSoft, sc) + 12;
    x += drawPrompt(g, x, y, "\uE000", "Pick / place", kInkSoft, sc) + 12;
    x += drawPrompt(g, x, y, "\uE002", "Send", kInkSoft, sc) + 12;
    x += drawPrompt(g, x, y, "\uE003", "Turn", kInkSoft, sc) + 12;
    x += drawPrompt(g, x, y, "\uE004", "Undo", kInkSoft, sc) + 12;
    drawPrompt(g, x, y, "SELECT", "Menu", kInkSoft, sc);
}
