// Host-side tests for the Bricks game's rules and physics. Run: tools/test.sh
// `bricks_test --bench` also times the simulation step.
#include "games/BricksLogic.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

using namespace bricks;

static int fails = 0;
static void check(const char* what, bool ok)
{
    if (!ok) { fails++; printf("FAIL %s\n", what); }
}
static void near(const char* what, float got, float want, float tol = 1e-3f)
{
    if (std::fabs(got - want) > tol) { fails++; printf("FAIL %-40s got %.4f want %.4f\n", what, got, want); }
}

static void emptyGrid(Game& g)
{
    for (auto& row : g.grid) for (auto& b : row) b = Brick();
}
static void put(Game& g, int r, int c, CellType t, int hp = 1)
{
    g.grid[r][c].type = t;
    g.grid[r][c].hp = (uint8_t)hp;
}
// Recounts bricks through a save/load (the count is private).
static void reload(Game& g)
{
    Game h;
    h.load(g.save());
    g = h;
}

static void testSweep()
{
    float t, nx, ny;
    // Face from the left: rect [0,10]x[0,10], r 3, from x -10 moving +20.
    check("face hit", sweepRect(-10, 5, 20, 0, 3, 0, 0, 10, 10, t, nx, ny));
    near("face t", t, 7.0f / 20); near("face nx", nx, -1); near("face ny", ny, 0);
    // From below, moving up.
    check("bottom hit", sweepRect(5, 20, 0, -20, 3, 0, 0, 10, 10, t, nx, ny));
    near("bottom t", t, 7.0f / 20); near("bottom ny", ny, 1);
    // Diagonally into the top-left corner: the normal points out of the corner.
    check("corner hit", sweepRect(-10, -10, 10, 10, 3, 0, 0, 10, 10, t, nx, ny));
    near("corner nx", nx, -0.7071f); near("corner ny", ny, -0.7071f);
    const float hx = -10 + 10 * t, hy = -10 + 10 * t;
    near("corner contact distance", std::sqrt(hx * hx + hy * hy), 3);
    // Grazing past the corner's rounding (inside the square-expanded box, but
    // 3.68 px from the corner): no hit.
    check("rounded corner miss", !sweepRect(2.4f, -7.6f, -10, 10, 3, 0, 0, 10, 10, t, nx, ny));
    // Passing 2.5 px above the top edge's corner: hits the corner circle.
    check("corner graze hit", sweepRect(-10, -2.5f, 30, 0, 3, 0, 0, 10, 10, t, nx, ny));
    check("corner graze normal up-left", nx < 0 && ny < 0);
    check("clear miss", !sweepRect(-10, -3.5f, 30, 0, 3, 0, 0, 10, 10, t, nx, ny));
    // Moving away from a touching rect: no hit; into it: t = 0.
    check("leaving", !sweepRect(-2.9f, 5, -5, 0, 3, 0, 0, 10, 10, t, nx, ny));
    check("overlap inwards", sweepRect(-2.9f, 5, 5, 0, 3, 0, 0, 10, 10, t, nx, ny) && t == 0);
    // Too short a move.
    check("short", !sweepRect(-10, 5, 5, 0, 3, 0, 0, 10, 10, t, nx, ny));
    // A move far longer than the rect still hits (no tunnelling).
    check("long move", sweepRect(-1000, 5, 5000, 0, 3, 0, 0, 10, 10, t, nx, ny));
    near("long move t", t, 997.0f / 5000, 1e-4f);
}

static void testPaddleAngles()
{
    float dx, dy;
    paddleBounce(0, 48, dx, dy);
    near("centre dx", dx, 0); near("centre dy", dy, -1);
    paddleBounce(24, 48, dx, dy);
    near("right end angle", std::atan2(dx, -dy) * 180 / 3.14159265f, kMaxBounceDeg, 0.01f);
    paddleBounce(-24, 48, dx, dy);
    near("left end angle", std::atan2(dx, -dy) * 180 / 3.14159265f, -kMaxBounceDeg, 0.01f);
    paddleBounce(100, 48, dx, dy);
    near("clamped", std::atan2(dx, -dy) * 180 / 3.14159265f, kMaxBounceDeg, 0.01f);
    float prev = -10;
    bool mono = true, up = true;
    for (int i = -30; i <= 30; i++) {
        paddleBounce((float)i, 48, dx, dy);
        if (dx < prev) mono = false;
        if (dy >= -0.4f) up = false;
        prev = dx;
    }
    check("angle grows along the paddle", mono);
    check("always upwards, never flat", up);
    // A wide paddle maps its own ends to the same extremes.
    paddleBounce(kPaddleWide * 0.5f, kPaddleWide, dx, dy);
    near("wide end angle", std::atan2(dx, -dy) * 180 / 3.14159265f, kMaxBounceDeg, 0.01f);

    // In the game: a ball falling on the paddle's right half leaves up and right.
    Game g;
    g.newGame(5);
    g.phase = Phase::Play;
    g.clearBalls();
    g.addBall(g.paddleX + 12, kPaddleY - 30, 0, 1);
    for (int i = 0; i < 120 && g.balls[0].dy > 0; i++) g.step(Controls());
    paddleBounce(12, kPaddleW, dx, dy);
    near("in game dx", g.balls[0].dx, dx, 1e-3f);
    check("in game goes up", g.balls[0].dy < 0);
}

// Balls caged between two full steel rows at absurd speeds never get out.
static void testNoTunnelling()
{
    Rng r;
    r.seed(1234);
    int escapes = 0, overlaps = 0;
    for (int shot = 0; shot < 400; shot++) {
        Game g;
        g.newGame(shot + 1);
        emptyGrid(g);
        for (int c = 0; c < kCols; c++) { put(g, 3, c, Steel); put(g, 9, c, Steel); }
        put(g, 0, 0, Normal);   // something left to break (out of reach)
        if (shot % 3 == 0) put(g, 6, (shot / 3) % kCols, Steel);   // an obstacle inside
        reload(g);
        g.phase = Phase::Play;
        g.clearBalls();
        const float lo = kGridY + 4 * kBrickH, hi = kGridY + 9 * kBrickH;
        const float speed = shot < 200 ? 300 + r.unit() * 3000 : 5000 + r.unit() * 30000;
        g.setSpeed(speed);
        const float a = r.unit() * 6.2831853f;
        g.addBall(kLeft + 10 + r.unit() * (kRight - kLeft - 20), lo + 8 + r.unit() * (hi - lo - 16), std::cos(a), std::sin(a));
        for (int s = 0; s < 600; s++) {
            g.step(Controls());
            const Ball& b = g.balls[0];
            if (!b.active || b.y < lo + kBallR - 0.05f || b.y > hi - kBallR + 0.05f || b.x < kLeft || b.x > kRight) {
                escapes++;
                break;
            }
            for (int rr = 0; rr < kRows; rr++)
                for (int cc = 0; cc < kCols; cc++) {
                    if (g.grid[rr][cc].type == Empty) continue;
                    float x0, y0, x1, y1;
                    Game::cellRect(rr, cc, x0, y0, x1, y1);
                    const float qx = std::fmax(x0, std::fmin(b.x, x1)), qy = std::fmax(y0, std::fmin(b.y, y1));
                    if (std::hypot(b.x - qx, b.y - qy) < kBallR - 0.05f) overlaps++;
                }
        }
    }
    check("no ball escapes a steel cage (400 random shots up to 35000 px/s)", escapes == 0);
    check("a ball never ends a step inside a brick", overlaps == 0);
    if (escapes || overlaps) printf("  escapes %d overlaps %d\n", escapes, overlaps);

    // A fast ball dropped on the paddle anywhere along it bounces off it.
    int lost = 0;
    for (int i = 0; i < 200; i++) {
        Game g;
        g.newGame(77);
        g.phase = Phase::Play;
        g.clearBalls();
        g.setSpeed(500 + 40.0f * i);   // up to 8500 px/s: 70 px a step
        const float off = (i % 9 - 4) * 2.0f;   // the drift keeps it over the paddle
        g.addBall(g.paddleX + off, 150, 0.2f * ((i & 1) ? 1 : -1), 1);
        bool up = false;
        for (int s = 0; s < 60 && !up; s++) {
            g.step(Controls());
            if (!g.balls[0].active || g.lives < kStartLives) break;
            up = g.balls[0].dy < 0 && g.balls[0].y < kPaddleY;
        }
        if (!up) lost++;
    }
    check("fast balls bounce off the paddle", lost == 0);
    if (lost) printf("  lost %d\n", lost);
}

static void testAntiLoop()
{
    Game g;
    g.newGame(3);
    g.phase = Phase::Play;
    g.clearBalls();
    Ball* b = g.addBall(200, 100, 1, 0);   // flat: the first bounce must tip it
    g.setSpeed(200);
    for (int i = 0; i < 400; i++) g.step(Controls());
    check("never flat after a bounce", std::fabs(b->dy) >= kMinVertical - 1e-4f);

    // Straight up and down in a one-brick-wide steel channel: gets nudged out.
    emptyGrid(g);
    for (int r = 0; r < kRows; r++) { put(g, r, 5, Steel); put(g, r, 7, Steel); }
    put(g, 9, 6, Steel);
    put(g, 0, 0, Normal);
    reload(g);
    g.phase = Phase::Play;
    g.clearBalls();
    float x0, y0, x1, y1;
    Game::cellRect(5, 6, x0, y0, x1, y1);
    b = g.addBall((x0 + x1) * 0.5f, y0, 0, -1);
    g.setSpeed(250);
    bool changed = false;
    for (int i = 0; i < 120 * 30 && !changed; i++) {
        g.step(Controls());
        changed = std::fabs(b->dx) > 0.05f;
    }
    check("a vertical loop gets nudged", changed);
}

static void testPowers()
{
    Game g;
    g.newGame(11);
    g.phase = Phase::Play;
    // Wide: grows, then shrinks back after its time.
    g.applyPower(Power::Wide);
    for (int i = 0; i < 120; i++) g.step(Controls{0, -1, false});
    near("wide paddle", g.paddleW, kPaddleWide);
    for (int i = 0; i < 120 * 16; i++) g.step(Controls{0, -1, false});
    near("wide wears off", g.paddleW, kPaddleW);

    // Multi: three balls (the stuck serve ball is launched first).
    g.newGame(11);
    g.applyPower(Power::Multi);
    check("multi: 3 balls", g.activeBalls() == 3);
    check("multi: in play", g.phase == Phase::Play);
    bool distinct = std::fabs(g.balls[0].dx - g.balls[1].dx) > 0.1f && std::fabs(g.balls[1].dx - g.balls[2].dx) > 0.1f;
    check("multi: different directions", distinct);
    for (int i = 0; i < 4; i++) g.applyPower(Power::Multi);
    check("multi: capped", g.activeBalls() == kMaxBalls);

    // Slow.
    g.newGame(11);
    g.applyPower(Power::Slow);
    near("slow scale", g.speedScale(), 0.65f);

    // Life, capped.
    g.newGame(11);
    g.applyPower(Power::Life);
    check("life +1", g.lives == kStartLives + 1);
    for (int i = 0; i < 20; i++) g.applyPower(Power::Life);
    check("lives capped", g.lives == kMaxLives);

    // Catch: the ball sticks to the paddle, then lets go by itself.
    g.newGame(11);
    g.phase = Phase::Play;
    g.clearBalls();
    g.applyPower(Power::Catch);
    g.addBall(g.paddleX + 5, kPaddleY - 40, 0, 1);
    bool stuck = false;
    for (int i = 0; i < 120 && !stuck; i++) { g.step(Controls()); stuck = g.balls[0].stuck; }
    check("catch: sticks", stuck);
    const float off = g.balls[0].x - g.paddleX;
    for (int i = 0; i < 60; i++) g.step(Controls{1, -1, false});
    near("catch: rides along", g.balls[0].x - g.paddleX, off, 0.01f);
    for (int i = 0; i < 120 * 3; i++) g.step(Controls());
    check("catch: releases itself", !g.balls[0].stuck && g.balls[0].dy < 0);
    // ...or at once with A.
    g.newGame(11);
    g.phase = Phase::Play;
    g.clearBalls();
    g.applyPower(Power::Catch);
    g.addBall(g.paddleX, kPaddleY - 40, 0, 1);
    for (int i = 0; i < 120 && !g.balls[0].stuck; i++) g.step(Controls());
    g.step(Controls{0, -1, true});
    check("catch: A releases", !g.balls[0].stuck);

    // A capsule falling onto the paddle is caught and applied.
    g.newGame(11);
    g.addDrop(Power::Slow, g.paddleX, 150);
    g.step(Controls{0, -1, true});   // serve, so time runs
    Event ev[kMaxEvents];
    g.takeEvents(ev, kMaxEvents);
    bool caught = false;
    for (int i = 0; i < 240 && !caught; i++) {
        g.step(Controls());
        const int n = g.takeEvents(ev, kMaxEvents);
        for (int k = 0; k < n; k++) caught |= ev[k].type == Ev::PowerCatch && ev[k].a == (uint8_t)Power::Slow;
    }
    check("drop caught", caught && g.slowTime() > 9);
    // One missed falls off the bottom.
    g.addDrop(Power::Wide, kLeft + 15, 200);
    g.paddleX = kRight - 40;
    for (int i = 0; i < 120; i++) g.step(Controls{1, -1, false});
    check("drop missed", !g.drops[0].active && g.wideTime() == 0);
}

static void testBricks()
{
    Game g;
    g.newGame(2);
    emptyGrid(g);
    put(g, 5, 5, Tough, 2);
    put(g, 0, 0, Normal);
    reload(g);
    g.phase = Phase::Play;
    g.clearBalls();
    float x0, y0, x1, y1;
    Game::cellRect(5, 5, x0, y0, x1, y1);
    g.addBall((x0 + x1) * 0.5f, y1 + 30, 0.05f, -1);
    for (int i = 0; i < 60 && g.grid[5][5].hp == 2; i++) g.step(Controls());
    check("tough: cracked first", g.grid[5][5].type == Tough && g.grid[5][5].hp == 1);
    g.clearBalls();
    g.addBall((x0 + x1) * 0.5f, y1 + 30, 0.05f, -1);
    for (int i = 0; i < 60 && g.grid[5][5].type != Empty; i++) g.step(Controls());
    check("tough: broken second", g.grid[5][5].type == Empty);

    // Bombs: the V in "Fuse" goes up in one chain from its point.
    int fuse = -1;
    for (int i = 0; i < levelCount(); i++) if (strcmp(level(i).name, "Fuse") == 0) fuse = i;
    check("Fuse level exists", fuse >= 0);
    g.startLevel(fuse);
    g.phase = Phase::Play;
    g.clearBalls();
    Game::cellRect(8, 6, x0, y0, x1, y1);
    g.addBall((x0 + x1) * 0.5f, y1 + 20, 0.02f, -1);
    for (int i = 0; i < 60 && g.grid[8][6].type != Empty; i++) g.step(Controls());
    int bombs = 0;
    for (auto& row : g.grid) for (auto& b : row) bombs += b.type == Bomb;
    check("bomb chain clears every bomb", bombs == 0);
    check("blasts reach the row above", g.grid[1][0].type == Empty && g.grid[1][12].type == Empty && g.grid[1][6].type != Empty);

    // Clearing the last brick ends the level.
    g.newGame(4);
    emptyGrid(g);
    put(g, 4, 4, Normal);
    reload(g);
    g.phase = Phase::Play;
    g.clearBalls();
    Game::cellRect(4, 4, x0, y0, x1, y1);
    g.addBall((x0 + x1) * 0.5f, y1 + 20, 0, -1);
    for (int i = 0; i < 60 && g.phase == Phase::Play; i++) g.step(Controls());
    check("level cleared", g.phase == Phase::Cleared && g.bricksLeft() == 0);
    const int lvl = g.levelIndex;
    g.nextLevel();
    check("next level serves", g.levelIndex == lvl + 1 && g.phase == Phase::Serve && g.bricksLeft() > 0);

    // Losing every ball costs a life; the last one ends the game.
    g.newGame(4);
    g.lives = 2;
    g.phase = Phase::Play;
    g.clearBalls();
    g.addBall(kLeft + 5, kPaddleY + 5, 0, 1);
    g.paddleX = kRight - 30;
    for (int i = 0; i < 60; i++) g.step(Controls());
    check("life lost, serving", g.lives == 1 && g.phase == Phase::Serve);
    g.phase = Phase::Play;
    g.clearBalls();
    g.addBall(kLeft + 5, kPaddleY + 5, 0, 1);
    for (int i = 0; i < 60; i++) g.step(Controls());
    check("game over", g.lives == 0 && g.phase == Phase::Over);
}

static void testLevels()
{
    check("at least 12 levels", levelCount() >= 12);
    for (int i = 0; i < levelCount(); i++) {
        std::string why;
        if (!validateLevel(level(i), &why)) { fails++; printf("FAIL level %d invalid: %s\n", i + 1, why.c_str()); }
    }
    Level walled = {"walled", {".............", "..###........", "..#r#........", "..###........"}};
    check("walled-in brick rejected", !validateLevel(walled));
    Level ceiling = {"ceiling", {"rrrrrrrrrrrrr", "#############"}};
    check("bricks above a full steel row rejected", !validateLevel(ceiling));
    Level steelOnly = {"steel", {"#############"}};
    check("steel only rejected", !validateLevel(steelOnly));
    Level shortRow = {"short", {"rrrr"}};
    check("short row rejected", !validateLevel(shortRow));
    Level letter = {"letter", {"rrrrrrxrrrrrr"}};
    check("bad letter rejected", !validateLevel(letter));
    Level pocket = {"pocket", {"#...........#", "#r#.........."}};
    check("brick open from above is fine", validateLevel(pocket));
    check("level index wraps", &level(levelCount()) == &level(0));
    check("speed rises", Game::baseSpeed(10) > Game::baseSpeed(0) && Game::maxSpeed(100) <= 330);
}

static void testSaveLoad()
{
    Game g;
    g.newGame(99);
    g.startLevel(6);
    g.score = 4321;
    g.lives = 4;
    Rng r;
    r.seed(5);
    for (int i = 0; i < 120 * 20; i++) {
        Controls c;
        c.target = 100 + r.unit() * 200;
        for (auto& b : g.balls) if (b.active && !b.stuck) { c.target = b.x + 4; break; }
        c.launch = i % 200 == 0;
        g.step(c);
        if (g.phase != Phase::Play && g.phase != Phase::Serve) break;
    }
    check("save test still playing", g.lives > 0 && g.score > 4321);
    const std::string s = g.save();
    Game h;
    check("load ok", h.load(s));
    check("round trip text", h.save() == s);
    check("round trip fields", h.levelIndex == g.levelIndex && h.score == g.score && h.lives == g.lives);
    check("round trip grid", memcmp(h.grid, g.grid, sizeof g.grid) == 0);
    check("loaded game serves", h.phase == Phase::Serve && h.activeBalls() == 1 && h.balls[0].stuck);
    check("bricks counted", h.bricksLeft() == g.bricksLeft());
    Game bad;
    check("reject garbage", !bad.load("hello"));
    check("reject short grid", !bad.load("BRK1 0 0 3 1 rrrr"));
    std::string zeroLives = s;
    zeroLives.replace(zeroLives.find(' ', zeroLives.find(' ', zeroLives.find(' ') + 1) + 1) + 1, 1, "0");
    check("reject zero lives", !bad.load(zeroLives));
    check("reject bad cell", !bad.load(s.substr(0, s.size() - 1) + "x"));
    std::string empty = s.substr(0, s.size() - kRows * kCols) + std::string(kRows * kCols, '.');
    check("reject a finished grid", !bad.load(empty));

    Score table[kTopScores] = {};
    check("score 0 not listed", insertScore(table, Score{0, 1, 0}) == -1);
    check("first", insertScore(table, Score{100, 2, 1}) == 0);
    check("better goes first", insertScore(table, Score{300, 3, 2}) == 0);
    check("tie goes after", insertScore(table, Score{100, 1, 3}) == 2);
    insertScore(table, Score{50, 1, 4});
    insertScore(table, Score{40, 1, 5});
    check("full: too low", insertScore(table, Score{10, 1, 6}) == -1);
    check("full: pushes out the last", insertScore(table, Score{60, 1, 7}) == 3 && table[4].score == 50);
}

static uint32_t replay(uint32_t seed, int steps, uint32_t* mid)
{
    Game g;
    g.newGame(seed);
    Rng in;
    in.seed(42);
    for (int i = 0; i < steps; i++) {
        Controls c;
        const int mode = (i / 300) % 3;
        if (mode == 0) c.axis = in.unit() * 2 - 1;
        else if (mode == 1) c.target = 40 + in.unit() * 320;
        else {   // follow the first ball, like a player
            for (auto& b : g.balls) if (b.active) { c.target = b.x + 6; break; }
        }
        c.launch = i % 97 == 0;
        g.step(c);
        if (g.phase == Phase::Cleared) g.nextLevel();
        if (g.phase == Phase::Over) g.newGame(seed + i);
        if (i == steps / 2 && mid) *mid = g.hash();
    }
    return g.hash();
}

static void testReplay()
{
    uint32_t m1 = 0, m2 = 0;
    const uint32_t a = replay(7, 120 * 120, &m1), b = replay(7, 120 * 120, &m2);
    check("replay: same seed, same game", a == b && m1 == m2);
    check("replay: other seed differs", replay(8, 120 * 120, nullptr) != a);
}

static void bench()
{
    Game g;
    g.newGame(1);
    g.startLevel(13);   // a dense one
    // Keep six balls in play for the whole run: a steel floor under the bricks.
    for (int c = 0; c < kCols; c++) g.grid[kRows - 1][c] = Brick{Steel, 1, 0};
    for (int c = 0; c < kCols; c++) if (g.grid[0][c].type == Empty) g.grid[0][c] = Brick{Normal, 1, 0};
    g.phase = Phase::Play;
    g.clearBalls();
    for (int i = 0; i < kMaxBalls; i++) g.addBall(60.0f + 50 * i, kGridY + 9 * kBrickH - 10, 0.3f + 0.1f * i, -1);
    g.setSpeed(330);
    const int n = 120 * 600;   // ten minutes of play
    int active = 0;
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < n; i++) {
        g.step(Controls{0, 200.0f + 100 * std::sin(i * 0.01f), false});
        active += g.activeBalls();
        if (g.phase != Phase::Play) { g.phase = Phase::Play; }
    }
    const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count() / n;
    printf("bricks bench: %.3f us per 1/120 s step (avg %.1f balls); per 60 fps frame (2 steps) %.3f us\n", us,
           (double)active / n, us * 2);
}

static void testHub()
{
    games::Hub h = hubSummary(nullptr, 0, 0, 0);
    check("hub: not played", h.status == "Not played yet" && h.lines.empty());
    Game g;
    g.levelIndex = 7;
    g.score = 1240;
    h = hubSummary(&g, 18420, 12, 1);
    check("hub: in progress", h.status == "Level 8 in progress \u00B7 1,240");
    check("hub: lines", h.lines.size() == 4 && h.lines[0] == "Best score 18,420" && h.lines[1] == "Furthest level 12" &&
                            h.lines[2] == "1 game played" && h.lines[3] == "Game in progress: level 8, 1,240 points");
    h = hubSummary(nullptr, 18420, 12, 23);
    check("hub: best", h.status == "Best 18,420" && h.lines.size() == 3 && h.lines[2] == "23 games played");
}

int main(int argc, char** argv)
{
    testSweep();
    testPaddleAngles();
    testNoTunnelling();
    testAntiLoop();
    testPowers();
    testBricks();
    testLevels();
    testSaveLoad();
    testReplay();
    testHub();
    if (argc > 1 && strcmp(argv[1], "--bench") == 0) bench();
    printf(fails ? "%d FAILED\n" : "bricks: all passed\n", fails);
    return fails != 0;
}
