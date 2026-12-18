#include "games/BricksScene.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>

#include "core/App.hpp"
#include "core/Date.hpp"
#include "core/Input.hpp"
#include "core/Json.hpp"
#include "core/Sound.hpp"
#include "core/Storage.hpp"
#include "games/GameList.hpp"
#include "scenes/DialogScene.hpp"
#include "ui/Focus.hpp"
#include "ui/Gfx.hpp"
#include "ui/Icons.hpp"
#include "ui/Theme.hpp"

using namespace theme;
using namespace bricks;

namespace {
const char* kFile = "games/bricks.json";
constexpr int kMaxStepsPerFrame = 12;   // after a stall, catch up at most 0.1 s

// Bottom screen layout.
constexpr float kPauseX = 274, kPauseY = 6, kPauseW = 40, kPauseH = 26;
constexpr float kHeaderH = 36;             // touches below this steer the paddle
constexpr float kStripX0 = 24, kStripX1 = 296;   // stylus x mapped across the field
constexpr float kBtnX = 8, kBtnW = 304, kBtnH = 40;

const u32 kAccentBricks = hex(0xF0763C);   // the game's accent (also suggested for its hub row)
const u32 kNeutral = hex(0x7B8A99);

u32 brickColor(int i)
{
    static const u32 kLight[7] = {hex(0xEF5B5B), hex(0xF59E42), hex(0xF2C94C), hex(0x5CC46A),
                                  hex(0x2EC4D6), hex(0x4F86E8), hex(0x9B6BE0)};
    static const u32 kDark[7] = {hex(0xE05555), hex(0xE58F3A), hex(0xDDB843), hex(0x4FB35E),
                                 hex(0x27B0C1), hex(0x4677D2), hex(0x8A5ECC)};
    return (g_dark ? kDark : kLight)[i % 7];
}

u32 powerColor(Power p)
{
    switch (p) {
    case Power::Wide: return hex(0x3B82F6);
    case Power::Multi: return hex(0x9B5DE5);
    case Power::Slow: return hex(0x14A99A);
    case Power::Catch: return hex(0x2EAA5C);
    default: return hex(0xE5484D);
    }
}

const char* powerName(Power p)
{
    switch (p) {
    case Power::Wide: return "Wide";
    case Power::Multi: return "Multi";
    case Power::Slow: return "Slow";
    case Power::Catch: return "Catch";
    default: return "Life";
    }
}

// Small white glyphs for the capsules (and the bottom screen's chips).
void powerGlyph(Gfx& g, Power p, float x, float y, float s, u32 c)
{
    switch (p) {
    case Power::Wide:   // arrows out to both sides
        g.rect(x - 3.5f * s, y - 0.8f * s, 7 * s, 1.6f * s, c);
        g.tri(x - 7 * s, y, x - 3.5f * s, y - 3 * s, x - 3.5f * s, y + 3 * s, c);
        g.tri(x + 7 * s, y, x + 3.5f * s, y - 3 * s, x + 3.5f * s, y + 3 * s, c);
        break;
    case Power::Multi:   // three balls
        for (int i = -1; i <= 1; i++) g.circle(x + i * 4.6f * s, y + (i == 0 ? -1.2f : 1.0f) * s, 1.9f * s, c);
        break;
    case Power::Slow:   // an hourglass
        g.tri(x - 3.2f * s, y - 3.6f * s, x + 3.2f * s, y - 3.6f * s, x, y, c);
        g.tri(x - 3.2f * s, y + 3.6f * s, x + 3.2f * s, y + 3.6f * s, x, y, c);
        break;
    case Power::Catch:   // a cup holding a ball
        g.rect(x - 5 * s, y + 1.6f * s, 10 * s, 1.6f * s, c);
        g.rect(x - 5 * s, y - 2 * s, 1.6f * s, 3.8f * s, c);
        g.rect(x + 3.4f * s, y - 2 * s, 1.6f * s, 3.8f * s, c);
        g.circle(x, y - 0.6f * s, 1.7f * s, c);
        break;
    default:   // a heart
        g.circle(x - 1.9f * s, y - 1.1f * s, 2.2f * s, c);
        g.circle(x + 1.9f * s, y - 1.1f * s, 2.2f * s, c);
        g.tri(x - 4.0f * s, y - 0.4f * s, x + 4.0f * s, y - 0.4f * s, x, y + 3.8f * s, c);
        break;
    }
}

void heart(Gfx& g, float x, float y, float s, u32 c) { powerGlyph(g, Power::Life, x, y, s, c); }

// "12,340".
void fmtScore(char* out, size_t n, int v)
{
    if (v < 1000) { snprintf(out, n, "%d", v); return; }
    if (v < 1000000) { snprintf(out, n, "%d,%03d", v / 1000, v % 1000); return; }
    snprintf(out, n, "%d,%03d,%03d", v / 1000000, v / 1000 % 1000, v % 1000);
}

u32 fieldTop() { return g_dark ? hex(0x18212B) : hex(0xF3F7FB); }
u32 fieldBottom() { return g_dark ? hex(0x111820) : hex(0xDFE8F0); }
u32 wallColor() { return g_dark ? hex(0x2C3946) : hex(0xC5D3DF); }
u32 wallEdge() { return g_dark ? hex(0x3B4B5B) : hex(0xE9EFF5); }
u32 ballColor() { return g_dark ? hex(0xF4F8FB) : hex(0x2A3744); }
} // namespace

BricksScene::BricksScene()
{
    storage::makeDir(storage::path("games"));
    load();
    aptHook(&hook_, aptHookCb, this);
}

BricksScene::~BricksScene()
{
    aptUnhook(&hook_);
    save();
}

void BricksScene::aptHookCb(APT_HookType hook, void* param)
{
    if (hook != APTHOOK_ONSUSPEND && hook != APTHOOK_ONSLEEP && hook != APTHOOK_ONEXIT) return;
    BricksScene* self = (BricksScene*)param;
    self->save();
    self->awayPause_ = true;   // back from HOME or sleep: paused, not mid-flight
}

// --- saving -------------------------------------------------------------------

void BricksScene::load()
{
    for (auto& s : scores_) s = Score();
    bool resumed = false;
    json::Ref root = json::load(storage::path(kFile));
    if (root) {
        json_t* arr = json_object_get(root.get(), "scores");
        if (json_is_array(arr)) {
            for (size_t i = 0; i < json_array_size(arr) && i < (size_t)kTopScores; i++) {
                json_t* o = json_array_get(arr, i);
                Score s;
                s.score = (int)json::integer(o, "score");
                s.level = (int)json::integer(o, "level");
                s.date = (int)json::integer(o, "date");
                insertScore(scores_, s);
            }
        }
        gamesPlayed_ = (int)json::integer(root.get(), "played");
        bestLevel_ = (int)json::integer(root.get(), "bestLevel");
        const std::string saved = json::str(root.get(), "game");
        if (!saved.empty() && game_.load(saved)) resumed = true;
    }
    if (!resumed) newGame();
    bannerT_ = 2.2f;
}

void BricksScene::save()
{
    if (noSave_) return;
    json::Ref root(json_object());
    json::set(root.get(), "version", 1);
    // A game that's over isn't carried on; one between levels resumes at the next.
    Game next = game_;
    const Game* kept = nullptr;
    if (game_.phase == Phase::Cleared) {
        next.nextLevel();
        kept = &next;
    } else if (game_.phase != Phase::Over) {
        kept = &game_;
    }
    if (kept) json::set(root.get(), "game", kept->save());
    json_t* arr = json_array();
    for (const Score& s : scores_) {
        if (s.score <= 0) continue;
        json_t* o = json_object();
        json::set(o, "score", s.score);
        json::set(o, "level", s.level);
        json::set(o, "date", s.date);
        json_array_append_new(arr, o);
    }
    json_object_set_new(root.get(), "scores", arr);
    json::set(root.get(), "played", gamesPlayed_);
    json::set(root.get(), "bestLevel", bestLevel_);
    // For the Games list: a game counts as in progress once it has points or a level behind it.
    const bool playing = kept && (kept->score > 0 || kept->levelIndex > 0);
    games::setHub(root.get(), hubSummary(playing ? kept : nullptr, scores_[0].score, bestLevel_, gamesPlayed_));
    json::save(storage::path(kFile), root.get());
}

// --- game flow ------------------------------------------------------------------

void BricksScene::newGame()
{
    game_.newGame((uint32_t)osGetTime() ^ 0x5bd1e995u);
    mode_ = Mode::Play;
    overHandled_ = false;
    lastRank_ = -1;
    partCount_ = 0;
    acc_ = 0;
    bannerT_ = 2.2f;
}

void BricksScene::pause()
{
    if (mode_ != Mode::Play || game_.phase == Phase::Over) return;
    mode_ = Mode::Paused;
    sound::play(Sfx::Toggle);
    save();
}

void BricksScene::resume()
{
    mode_ = Mode::Play;
    acc_ = 0;
    sound::play(Sfx::Toggle);
}

void BricksScene::gameOver()
{
    if (overHandled_) return;
    overHandled_ = true;
    gamesPlayed_++;
    bestLevel_ = std::max(bestLevel_, game_.levelIndex + 1);
    Score s;
    s.score = game_.score;
    s.level = game_.levelIndex + 1;
    s.date = date::today();
    lastRank_ = insertScore(scores_, s);
    save();
}

float BricksScene::paddleTarget(float touchX) const
{
    const float lo = kLeft + game_.paddleW * 0.5f, hi = kRight - game_.paddleW * 0.5f;
    const float f = std::clamp((touchX - kStripX0) / (kStripX1 - kStripX0), 0.0f, 1.0f);
    return lo + f * (hi - lo);
}

void BricksScene::spawnParticles(float x, float y, u32 color, int n, float power)
{
    for (int i = 0; i < n; i++) {
        Particle* p;
        if (partCount_ < kMaxParticles) p = &parts_[partCount_++];
        else p = &parts_[(int)(game_.rng.s >> 3) % kMaxParticles];   // full: reuse one (cosmetic)
        // Cosmetic spread from a cheap hash, so the game's own random numbers
        // (and replays) aren't touched.
        const uint32_t h = (uint32_t)(i * 2654435761u) ^ (uint32_t)(x * 131 + y * 7);
        const float a = (h % 628) * 0.01f, sp = power * (0.4f + ((h >> 10) % 100) * 0.006f);
        p->x = x + ((int)(h >> 3 & 15) - 8) * 0.8f;
        p->y = y + ((int)(h >> 7 & 7) - 4) * 0.8f;
        p->vx = std::cos(a) * sp;
        p->vy = std::sin(a) * sp - power * 0.3f;
        p->life = 0.45f + ((h >> 17) % 30) * 0.01f;
        p->color = color;
    }
}

void BricksScene::stepParticles(float dt)
{
    for (int i = 0; i < partCount_;) {
        Particle& p = parts_[i];
        p.life -= dt;
        if (p.life <= 0) { p = parts_[--partCount_]; continue; }
        p.vy += 380 * dt;
        p.x += p.vx * dt;
        p.y += p.vy * dt;
        i++;
    }
}

void BricksScene::handleEvents()
{
    Event ev[kMaxEvents];
    const int n = game_.takeEvents(ev, kMaxEvents);
    bool blip = false, crack = false;
    for (int i = 0; i < n; i++) {
        const Event& e = ev[i];
        switch (e.type) {
        case Ev::BrickBreak: {
            const u32 c = e.a == Tough ? hex(0x7D8CA3) : e.a == Bomb ? hex(0xF59E42) : brickColor(e.b);
            spawnParticles(e.x, e.y, c, 6, 110);
            crack = true;
            break;
        }
        case Ev::Explode:
            spawnParticles(e.x, e.y, hex(0xFFC857), 8, 190);
            sound::play(Sfx::Close);
            break;
        case Ev::BrickHit: case Ev::Steel: case Ev::Paddle: case Ev::Launch: blip = true; break;
        case Ev::Wall: break;   // quiet: the walls are hit all the time
        case Ev::PowerCatch:
            spawnParticles(e.x, e.y, powerColor((Power)e.a), 6, 90);
            sound::play(Sfx::Success);
            break;
        case Ev::LifeLost: sound::play(Sfx::Error); break;
        case Ev::LevelClear: sound::play(Sfx::Chime); clearedT_ = 0; break;
        case Ev::GameOver: gameOver(); break;
        default: break;
        }
    }
    if (crack) sound::play(Sfx::Toggle);
    else if (blip && sfxCool_ <= 0) { sound::play(Sfx::Tap); sfxCool_ = 0.05f; }
}

// --- update ---------------------------------------------------------------------

void BricksScene::update(App& app, const Input& in, float dt)
{
    const bool backTap = back_.update(in);
    pauseHeld_ = in.holdingIn(kPauseX, kPauseY, kPauseW, kPauseH);
    if (sfxCool_ > 0) sfxCool_ -= dt;
    if (bannerT_ > 0) bannerT_ -= dt;
    if (awayPause_) {
        awayPause_ = false;
        if (mode_ == Mode::Play && game_.phase == Phase::Play) mode_ = Mode::Paused;
    }
    if (!frozen_) stepParticles(dt);

    // --- high scores
    if (mode_ == Mode::Scores) {
        pressed_ = in.holdingIn(kBtnX, 190, kBtnW, kBtnH) ? 0 : -1;
        if (in.pressed(KEY_B | KEY_A | KEY_START) || backTap || in.tappedIn(kBtnX, 190, kBtnW, kBtnH)) {
            sound::play(Sfx::Close);
            mode_ = beforeScores_;
        }
        return;
    }

    // --- pause menu: Resume, New game, High scores; B leaves (all saved)
    if (mode_ == Mode::Paused) {
        pressed_ = -1;
        for (int i = 0; i < 3; i++)
            if (in.holdingIn(kBtnX, 48 + i * 50.0f, kBtnW, kBtnH)) pressed_ = i;
        if (in.pressed(KEY_START | KEY_SELECT) || in.tappedIn(kPauseX, kPauseY, kPauseW, kPauseH) ||
            in.tappedIn(kBtnX, 48, kBtnW, kBtnH) || in.pressed(KEY_A)) {
            resume();
        } else if (in.tappedIn(kBtnX, 98, kBtnW, kBtnH) || in.pressed(KEY_X)) {
            sound::play(Sfx::Open);
            app.push(std::make_unique<DialogScene>(
                "Start a new game?", "This game ends here (its score isn't kept).", "New game", "Cancel",
                [this](App&, bool ok) {
                    if (!ok) return;
                    newGame();
                    save();
                }, true));
        } else if (in.tappedIn(kBtnX, 148, kBtnW, kBtnH) || in.pressed(KEY_Y)) {
            sound::play(Sfx::Open);
            beforeScores_ = Mode::Paused;
            mode_ = Mode::Scores;
        } else if (in.pressed(KEY_B) || backTap) {
            sound::play(Sfx::Close);
            save();   // now, so the Games list shows it
            app.pop();
        }
        return;
    }

    // --- playing
    if (game_.phase == Phase::Over) {
        pressed_ = -1;
        for (int i = 0; i < 2; i++)
            if (in.holdingIn(kBtnX, 128 + i * 50.0f, kBtnW, kBtnH)) pressed_ = i;
        if (in.pressed(KEY_A | KEY_START) || in.tappedIn(kBtnX, 128, kBtnW, kBtnH)) {
            sound::play(Sfx::Open);
            newGame();
            save();
        } else if (in.pressed(KEY_Y) || in.tappedIn(kBtnX, 178, kBtnW, kBtnH)) {
            sound::play(Sfx::Open);
            beforeScores_ = Mode::Play;
            mode_ = Mode::Scores;
        } else if (in.pressed(KEY_B) || backTap) {
            sound::play(Sfx::Close);
            save();   // now, so the Games list shows it
            app.pop();
        }
        return;
    }

    if (in.pressed(KEY_START | KEY_SELECT) || in.tappedIn(kPauseX, kPauseY, kPauseW, kPauseH)) {
        pause();
        return;
    }
    if (in.pressed(KEY_B) || backTap) {
        if (game_.phase == Phase::Play) { pause(); return; }   // mid-flight: pause first
        sound::play(Sfx::Close);
        save();
        app.pop();
        return;
    }

    // Level cleared: a moment for the banner, then the next level.
    if (game_.phase == Phase::Cleared) {
        clearedT_ += dt;
        if (clearedT_ > 1.8f || (clearedT_ > 0.5f && (in.pressed(KEY_A) || in.tap))) {
            game_.nextLevel();
            bannerT_ = 2.2f;
            acc_ = 0;
            partCount_ = 0;
            save();
        }
        return;
    }

    // Controls for this frame's steps.
    Controls c;
    if (in.touchDown) touchMoves_ = in.y >= kHeaderH;
    if (in.touching && touchMoves_) {
        touchX_ = touchX_ < 0 ? (float)in.x : touchX_ + ((float)in.x - touchX_) * 0.6f;   // steadies the jitter
        c.target = paddleTarget(touchX_);
    } else {
        touchX_ = -1;
        circlePosition cp;
        hidCircleRead(&cp);
        float axis = 0;
        if (in.held & KEY_DLEFT) axis -= 1;
        if (in.held & KEY_DRIGHT) axis += 1;
        if (axis == 0 && std::abs(cp.dx) > 18)
            axis = std::clamp((cp.dx - (cp.dx > 0 ? 18 : -18)) / 120.0f, -1.0f, 1.0f);
        c.axis = axis;
    }
    c.launch = in.pressed(KEY_A) || (in.tap && touchMoves_);
    if (autoplay_) {   // debug: chase the lowest falling ball
        const Ball* best = nullptr;
        for (const Ball& b : game_.balls)
            if (b.active && !b.stuck && (!best || b.y > best->y)) best = &b;
        c.target = best ? best->x + (best->dx > 0 ? 6.0f : -6.0f) : game_.paddleX;
        c.launch = true;
    }
    if (frozen_) return;

    acc_ += dt;
    int steps = 0;
    while (acc_ >= kStep && steps < kMaxStepsPerFrame) {
        game_.step(c);
        c.launch = false;   // a press counts once
        acc_ -= kStep;
        steps++;
        if (game_.phase == Phase::Cleared || game_.phase == Phase::Over) { acc_ = 0; break; }
    }
    if (steps == kMaxStepsPerFrame) acc_ = 0;
    handleEvents();
    if (autoplay_ && game_.phase == Phase::Over) { newGame(); }
}

// --- top screen -------------------------------------------------------------------

void BricksScene::drawBrick(Gfx& g, int row, int col)
{
    const Brick& b = game_.grid[row][col];
    float x0, y0, x1, y1;
    Game::cellRect(row, col, x0, y0, x1, y1);
    const float x = x0 + 1, y = y0 + 1, w = x1 - x0 - 2, h = y1 - y0 - 2;
    switch (b.type) {
    case Normal: {
        const u32 c = brickColor(b.color);
        g.rect(x, y, w, h, c);
        g.rect(x, y, w, 3, lerp(c, kWhite, 0.35f));
        g.rect(x, y + h - 2, w, 2, lerp(c, hex(0x000000), 0.18f));
        break;
    }
    case Tough: {
        const u32 c = b.hp >= 2 ? (g_dark ? hex(0x6A7B92) : hex(0x5E6F86)) : (g_dark ? hex(0x8C9AAE) : hex(0x93A2B6));
        g.rect(x, y, w, h, c);
        g.rect(x, y, w, 2, lerp(c, kWhite, 0.3f));
        g.rect(x, y + h - 2, w, 2, lerp(c, hex(0x000000), 0.25f));
        if (b.hp >= 2) {   // rivets
            g.rect(x + 3, y + h * 0.5f - 1, 2, 2, lerp(c, kWhite, 0.55f));
            g.rect(x + w - 5, y + h * 0.5f - 1, 2, 2, lerp(c, kWhite, 0.55f));
        } else {           // cracked
            const u32 k = lerp(c, hex(0x000000), 0.45f);
            g.line(x + w * 0.38f, y + 1, x + w * 0.5f, y + h * 0.55f, 1.2f, k);
            g.line(x + w * 0.5f, y + h * 0.55f, x + w * 0.62f, y + h - 1, 1.2f, k);
        }
        break;
    }
    case Steel: {
        const u32 top = g_dark ? hex(0x7A8794) : hex(0xC3CDD6), bot = g_dark ? hex(0x4F5B66) : hex(0x8E9BA8);
        g.rectV(x, y, w, h, top, bot);
        g.line(x + w * 0.2f, y + h, x + w * 0.2f + h, y, 2, hex(0xFFFFFF, 0x50));
        g.rect(x, y, w, 1, hex(0xFFFFFF, 0x70));
        break;
    }
    case Bomb: {
        const u32 body = g_dark ? hex(0x39424D) : hex(0x3A4350);
        g.rect(x, y, w, h, body);
        g.rect(x, y, w, 2, lerp(body, kWhite, 0.2f));
        g.circle(x + w * 0.5f, y + h * 0.5f + 0.5f, 3.2f, hex(0xF59E42));
        g.circle(x + w * 0.5f, y + h * 0.5f + 0.5f, 1.5f, hex(0xFFE08A));
        g.rect(x + 3, y + h * 0.5f, 4, 1, hex(0xF59E42, 0xB0));
        g.rect(x + w - 7, y + h * 0.5f, 4, 1, hex(0xF59E42, 0xB0));
        break;
    }
    default: break;
    }
}

void BricksScene::drawDrop(Gfx& g, const Drop& d)
{
    const u32 c = powerColor(d.kind);
    const float x = d.x - kDropW * 0.5f, y = d.y - kDropH * 0.5f;
    g.roundRect(x, y + 1.5f, kDropW, kDropH, kDropH * 0.5f, hex(0x000000, 0x30));
    g.roundRectV(x, y, kDropW, kDropH, kDropH * 0.5f, lerp(c, kWhite, 0.25f), c);
    powerGlyph(g, d.kind, d.x, d.y, 0.85f, kWhite);
}

void BricksScene::drawField(Gfx& g)
{
    g.setDepth(depth::kBackground);
    g.rectV(0, 0, kFieldW, kFieldH, fieldTop(), fieldBottom());
    for (float x = kLeft + kBrickW; x < kRight - 1; x += kBrickW) g.rect(x, kTop, 1, kFieldH - kTop, kGrid);   // faint grid
    for (float y = kGridY + kBrickH * 2; y < kFieldH; y += kBrickH * 2) g.rect(kLeft, y, kRight - kLeft, 1, kGrid);
    // Walls.
    g.rect(0, 0, kLeft, kFieldH, wallColor());
    g.rect(kRight, 0, kFieldW - kRight, kFieldH, wallColor());
    g.rect(kLeft, 0, kRight - kLeft, kTop, wallColor());
    g.rect(kLeft - 1, kTop, 1, kFieldH - kTop, wallEdge());
    g.rect(kRight, kTop, 1, kFieldH - kTop, wallEdge());
    g.rect(kLeft - 1, kTop - 1, kRight - kLeft + 2, 1, wallEdge());

    g.setDepth(depth::kPanel);
    for (int r = 0; r < kRows; r++)
        for (int c = 0; c < kCols; c++)
            if (game_.grid[r][c].type != Empty) drawBrick(g, r, c);

    // Sparks.
    for (int i = 0; i < partCount_; i++) {
        const Particle& p = parts_[i];
        g.rect(p.x - 1.5f, p.y - 1.5f, 3, 3, fade(p.color, std::min(1.0f, p.life * 3)));
    }

    g.setDepth(depth::kContent);
    for (const Drop& d : game_.drops)
        if (d.active) drawDrop(g, d);

    // Paddle: brighter while Catch is on.
    g.setDepth(depth::kHero);
    const float px = game_.paddleX - game_.paddleW * 0.5f;
    const u32 pc = game_.catchTime() > 0 ? powerColor(Power::Catch) : kAccent;
    g.roundRect(px, kPaddleY + 2, game_.paddleW, kPaddleH, 3.5f, hex(0x000000, 0x28));
    g.roundRectV(px, kPaddleY, game_.paddleW, kPaddleH, 3.5f, lerp(pc, kWhite, 0.35f), lerp(pc, hex(0x000000), 0.1f));
    if (game_.wideTime() > 0 && game_.wideTime() < 2.5f && std::fmod(game_.wideTime(), 0.5f) < 0.25f)
        g.roundRect(px, kPaddleY, game_.paddleW, kPaddleH, 3.5f, hex(0xFFFFFF, 0x60));   // about to shrink

    for (const Ball& b : game_.balls) {
        if (!b.active) continue;
        g.circle(b.x, b.y, kBallR + 0.3f, ballColor());
        g.rect(b.x - 1.4f, b.y - 1.6f, 1.2f, 1.2f, g_dark ? hex(0xFFFFFF) : hex(0xFFFFFF, 0x90));
    }
}

void BricksScene::drawCard(Gfx& g, const char* title, const char* line1, const char* line2)
{
    g.setDepth(depth::kHero);
    const float w = 250, h = line2 ? 92 : 72, x = (kFieldW - w) * 0.5f, y = 82;
    g.roundRect(x, y + 3, w, h, 12, kShadow);
    g.roundRect(x, y, w, h, 12, ui(hex(0xFFFFFF, 0xF4)));
    g.text(title, kFieldW * 0.5f, y + 10, 0.85f, kInk, Align::Center);
    if (line1) g.text(line1, kFieldW * 0.5f, y + 44, 0.5f, kInkSoft, Align::Center);
    if (line2) g.text(line2, kFieldW * 0.5f, y + 64, 0.5f, kInkSoft, Align::Center);
}

void BricksScene::drawScores(Gfx& g)
{
    g.setDepth(depth::kHero);
    const float w = 300, h = 196, x = 50, y = 22;
    g.roundRect(x, y + 3, w, h, 12, kShadow);
    g.roundRect(x, y, w, h, 12, ui(hex(0xFFFFFF, 0xF4)));
    g.text("High scores", kFieldW * 0.5f, y + 10, 0.75f, kInk, Align::Center);
    const float cx[4] = {x + 22, x + 150, x + 196, x + w - 18};
    g.text("Score", cx[1], y + 44, 0.4f, kInkSoft, Align::Right);
    g.text("Level", cx[2], y + 44, 0.4f, kInkSoft, Align::Center);
    g.text("Date", cx[3], y + 44, 0.4f, kInkSoft, Align::Right);
    char buf[48];
    int shown = 0;
    for (int i = 0; i < kTopScores; i++) {
        const Score& s = scores_[i];
        if (s.score <= 0) continue;
        const float ry = y + 62 + i * 25;
        const bool mine = i == lastRank_;
        if (mine) g.roundRect(x + 10, ry - 3, w - 20, 23, 6, fade(kAccentBricks, 0.18f));
        snprintf(buf, sizeof buf, "%d", i + 1);
        g.text(buf, cx[0], ry, 0.52f, mine ? kAccentBricks : kInkSoft);
        fmtScore(buf, sizeof buf, s.score);
        g.text(buf, cx[1], ry, 0.55f, kInk, Align::Right);
        snprintf(buf, sizeof buf, "%d", s.level);
        g.text(buf, cx[2], ry, 0.52f, kInk, Align::Center);
        if (s.date > 0) {
            const date::Ymd d = date::unpack(s.date);
            g.text(date::monthDayYear(d.y, d.m, d.d).c_str(), cx[3], ry, 0.45f, kInkSoft, Align::Right);
        }
        shown++;
    }
    if (!shown) g.text("No scores yet: finish a game to get on the board.", kFieldW * 0.5f, y + 110, 0.45f, kInkSoft, Align::Center);
}

void BricksScene::drawTop(Gfx& g)
{
    drawField(g);

    char a[64], b[64];
    if (mode_ == Mode::Scores) {
        g.setDepth(depth::kContent);
        g.rect(0, 0, kFieldW, kFieldH, g_dark ? hex(0x000000, 0x70) : hex(0xFFFFFF, 0x80));
        drawScores(g);
        return;
    }
    if (mode_ == Mode::Paused) {
        g.setDepth(depth::kContent);
        g.rect(0, 0, kFieldW, kFieldH, g_dark ? hex(0x000000, 0x70) : hex(0xFFFFFF, 0x80));
        snprintf(a, sizeof a, "Level %d \u00B7 %s", game_.levelIndex + 1, level(game_.levelIndex).name);
        drawCard(g, "Paused", a, "START or A carries on");
        return;
    }
    if (game_.phase == Phase::Over) {
        g.setDepth(depth::kContent);
        g.rect(0, 0, kFieldW, kFieldH, g_dark ? hex(0x000000, 0x70) : hex(0xFFFFFF, 0x80));
        char sc[24];
        fmtScore(sc, sizeof sc, game_.score);
        snprintf(a, sizeof a, "Score %s \u00B7 level %d", sc, game_.levelIndex + 1);
        if (lastRank_ == 0) snprintf(b, sizeof b, "A new best score!");
        else if (lastRank_ > 0) snprintf(b, sizeof b, "Number %d on your high scores", lastRank_ + 1);
        else b[0] = 0;
        drawCard(g, "Game over", a, b[0] ? b : nullptr);
        return;
    }
    if (game_.phase == Phase::Cleared) {
        snprintf(a, sizeof a, "Level %d clear!", game_.levelIndex + 1);
        snprintf(b, sizeof b, "Next: %s", level(game_.levelIndex + 1).name);
        drawCard(g, a, b, nullptr);
        return;
    }
    // Level name as it starts, and how to serve.
    g.setDepth(depth::kHero);
    if (bannerT_ > 0) {
        const float t = std::min(1.0f, bannerT_ * 2);
        snprintf(a, sizeof a, "Level %d \u00B7 %s", game_.levelIndex + 1, level(game_.levelIndex).name);
        const float w = g.textWidth(a, 0.6f) + 28;
        g.roundRect((kFieldW - w) * 0.5f, 168, w, 26, 13, fade(ui(hex(0xFFFFFF, 0xE8)), t));
        g.text(a, kFieldW * 0.5f, 172, 0.6f, fade(kInk, t), Align::Center);
    }
    if (game_.phase == Phase::Serve && !frozen_)
        g.text("\uE000 or tap to launch", kFieldW * 0.5f, 200, 0.45f, kInkSoft, Align::Center);
}

// --- bottom screen ------------------------------------------------------------------

void BricksScene::drawStats(Gfx& g)
{
    drawPanel(g, 8, 40, 304, 66);
    char buf[32];
    g.text("Score", 20, 46, 0.42f, kInkSoft);
    fmtScore(buf, sizeof buf, game_.score);
    g.text(buf, 20, 62, 0.95f, kInk);

    g.line(150, 50, 150, 96, 1, inkA(0x1C));
    g.text("Level", 162, 46, 0.42f, kInkSoft);
    snprintf(buf, sizeof buf, "%d", game_.levelIndex + 1);
    const float lw = g.text(buf, 162, 62, 0.95f, kInk);
    g.textFit(level(game_.levelIndex).name, 166 + lw, 76, 236 - 166 - lw, 0.42f, kInkSoft);

    g.line(236, 50, 236, 96, 1, inkA(0x1C));
    g.text("Lives", 248, 46, 0.42f, kInkSoft);
    const int shown = std::min(game_.lives, 4);
    for (int i = 0; i < shown; i++) heart(g, 256 + i * 14.0f, 80, 1.25f, powerColor(Power::Life));
    if (game_.lives > 4) {
        snprintf(buf, sizeof buf, "+%d", game_.lives - 4);
        g.text(buf, 248, 88, 0.38f, kInkSoft);
    }
    if (game_.lives == 0) g.text("None", 248, 66, 0.55f, kInkSoft);
}

void BricksScene::drawStrip(Gfx& g)
{
    // Active powers, or the best score.
    char buf[48];
    const float timed[3] = {game_.wideTime(), game_.slowTime(), game_.catchTime()};
    const Power kinds[3] = {Power::Wide, Power::Slow, Power::Catch};
    const float total[3] = {15, 10, 15};
    float x = 10;
    for (int i = 0; i < 3; i++) {
        if (timed[i] <= 0) continue;
        const u32 c = powerColor(kinds[i]);
        g.roundRect(x, 112, 92, 20, 10, fade(c, 0.18f));
        g.roundRect(x + 3, 115, 24, 14, 7, c);
        powerGlyph(g, kinds[i], x + 15, 122, 0.95f, kWhite);
        g.text(powerName(kinds[i]), x + 31, 114, 0.42f, kInk);
        g.rect(x + 66, 121, 20, 3, fade(c, 0.3f));
        g.rect(x + 66, 121, 20 * std::min(1.0f, timed[i] / total[i]), 3, c);
        x += 98;
    }
    if (x == 10) {
        if (scores_[0].score > 0) {
            char sc[24];
            fmtScore(sc, sizeof sc, scores_[0].score);
            snprintf(buf, sizeof buf, "Best %s", sc);
            g.text(buf, 16, 114, 0.45f, kInkSoft);
        }
        if (game_.activeBalls() > 1) {
            snprintf(buf, sizeof buf, "%d balls", game_.activeBalls());
            g.text(buf, 304, 114, 0.45f, kInkSoft, Align::Right);
        }
    }

    // The touch strip: where the paddle is across the field.
    drawPanel(g, 8, 138, 304, 72);
    g.text("Slide anywhere to move \u00B7 tap to launch", 160, 144, 0.4f, kInkSoft, Align::Center);
    const float ty = 182;
    g.roundRect(kStripX0, ty - 2, kStripX1 - kStripX0, 4, 2, inkA(0x18));
    const float lo = kLeft + game_.paddleW * 0.5f, hi = kRight - game_.paddleW * 0.5f;
    const float f = hi > lo ? (game_.paddleX - lo) / (hi - lo) : 0.5f;
    const float mx = kStripX0 + f * (kStripX1 - kStripX0);
    const float mw = game_.paddleW * (kStripX1 - kStripX0) / (kRight - kLeft);
    const u32 pc = game_.catchTime() > 0 ? powerColor(Power::Catch) : kAccent;
    g.roundRect(mx - mw * 0.5f, ty - 6, mw, 12, 6, pc);
    if (touchX_ >= 0) g.ring(touchX_, ty, 11, 13, fade(pc, 0.5f), 24);
}

void BricksScene::drawBottom(Gfx& g)
{
    back_.draw(g);

    if (mode_ == Mode::Scores) {
        g.text("High scores", kBackRight + 4, 9, 0.6f, kInk);
        drawPanel(g, 8, 40, 304, 140);
        char buf[64];
        snprintf(buf, sizeof buf, "%d", gamesPlayed_);
        g.text("Games played", 22, 54, 0.45f, kInkSoft);
        g.text(buf, 298, 50, 0.6f, kInk, Align::Right);
        snprintf(buf, sizeof buf, "%d", bestLevel_);
        g.text("Furthest level", 22, 84, 0.45f, kInkSoft);
        g.text(buf, 298, 80, 0.6f, kInk, Align::Right);
        if (scores_[0].score > 0) {
            fmtScore(buf, sizeof buf, scores_[0].score);
            g.text("Best score", 22, 114, 0.45f, kInkSoft);
            g.text(buf, 298, 110, 0.6f, kInk, Align::Right);
        }
        g.text("Levels repeat a little faster after the last.", 160, 150, 0.4f, kInkSoft, Align::Center);
        drawButton(g, kBtnX, 190, kBtnW, kBtnH, "Done", pressed_ == 0, kAccentBricks);
        return;
    }

    if (mode_ == Mode::Paused) {
        g.text("Paused", kBackRight + 4, 9, 0.6f, kInk);
        const char* labels[3] = {"Resume", "New game", "High scores"};
        for (int i = 0; i < 3; i++)
            drawButton(g, kBtnX, 48 + i * 50.0f, kBtnW, kBtnH, labels[i], pressed_ == i, i == 0 ? kAccentBricks : kNeutral);
        drawHints(g, "\uE000 Resume   \uE002 New   \uE003 Scores   \uE001 Quit (saved)");
        return;
    }

    g.text("Bricks", kBackRight + 4, 9, 0.6f, kInk);
    // Pause button.
    focus::add(kPauseX, kPauseY, kPauseW, kPauseH);
    g.roundRect(kPauseX, kPauseY + 1, kPauseW, kPauseH, kPauseH * 0.5f, kShadow);
    const u32 face = pauseHeld_ ? ui(hex(0xDCE6EF)) : ui(hex(0xFFFFFF, 0xE8));
    g.roundRect(kPauseX, kPauseY, kPauseW, kPauseH, kPauseH * 0.5f, face);
    drawIcon(g, IconId::Pause, kPauseX + kPauseW * 0.5f, kPauseY + kPauseH * 0.5f, 16, kInk, face | 0xFF000000u);

    drawStats(g);
    if (game_.phase == Phase::Over) {
        drawButton(g, kBtnX, 128, kBtnW, kBtnH, "Play again", pressed_ == 0, kAccentBricks);
        drawButton(g, kBtnX, 178, kBtnW, kBtnH, "High scores", pressed_ == 1, kNeutral);
        return;
    }
    drawStrip(g);
    drawHints(g, "\uE000 Launch   \uE077 Move   START Pause   \uE001 Back");
}

// --- debug screens ------------------------------------------------------------------

void BricksScene::debugDemo()
{
    noSave_ = true;
    frozen_ = true;
    game_.newGame(2024);
    game_.startLevel(7);   // "Tide"
    game_.score = 1240;
    game_.lives = 3;
    // Some bricks already gone, one tough brick cracked.
    const int gone[][2] = {{5, 0}, {4, 2}, {3, 4}, {2, 5}, {3, 5}, {5, 6}, {2, 7}, {5, 9}};
    for (auto& p : gone) game_.grid[p[0]][p[1]] = Brick();
    game_.grid[5][12].hp = 1;
    game_.clearBalls();
    game_.phase = Phase::Play;
    game_.paddleX = 170;
    game_.addBall(236, 120, 0.5f, 0.86f);
    game_.addDrop(Power::Multi, 132, 150);
    game_.applyPower(Power::Slow);
    float x0, y0, x1, y1;
    Game::cellRect(3, 5, x0, y0, x1, y1);
    spawnParticles((x0 + x1) * 0.5f, (y0 + y1) * 0.5f, brickColor(4), 6, 110);
    Game::cellRect(5, 6, x0, y0, x1, y1);
    spawnParticles((x0 + x1) * 0.5f, (y0 + y1) * 0.5f, hex(0x7D8CA3), 6, 110);
    stepParticles(0.08f);
    bannerT_ = 0;
}

void BricksScene::debugAuto()
{
    noSave_ = true;
    autoplay_ = true;
    game_.newGame(7);
    bannerT_ = 2.2f;
}

void BricksScene::debugPause()
{
    debugDemo();
    mode_ = Mode::Paused;
}

void BricksScene::debugScores()
{
    noSave_ = true;
    const int today = date::today();
    const Score fake[] = {{18420, 9, date::addDays(today, -2)}, {12960, 7, date::addDays(today, -9)},
                          {9870, 5, date::addDays(today, -1)}, {4410, 3, today}, {1650, 2, date::addDays(today, -30)}};
    for (auto& s : scores_) s = Score();
    for (const Score& s : fake) insertScore(scores_, s);
    lastRank_ = 3;
    gamesPlayed_ = 14;
    bestLevel_ = 9;
    mode_ = Mode::Scores;
}
