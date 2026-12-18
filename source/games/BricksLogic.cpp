#include "games/BricksLogic.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace bricks {

namespace {
constexpr float kPi = 3.14159265f;
constexpr float kStickSpeed = 310;      // paddle top speed with the Circle Pad / D-Pad
constexpr float kStickAccel = 1700;     // speeding up
constexpr float kStickBrake = 4200;     // stopping or turning round
constexpr float kTouchSpeed = 1500;     // the paddle chasing the stylus
constexpr float kDropSpeed = 72;
constexpr float kWideSec = 15, kSlowSec = 10, kCatchSec = 15, kCatchHold = 3;
constexpr int kDropChance = 13;         // percent, per broken brick
constexpr int kDullLimit = 14;          // wall/steel bounces before a nudge

const char kColorLetters[] = "roygcbp";

// ---------------------------------------------------------------------------
// Levels. Original layouts; 13 columns, up to 10 rows.
const Level kLevels[] = {
    {"Sunrise", {
        ".............",
        "....yyyyy....",
        "..ooooooooo..",
        ".rrrrrrrrrrr.",
        "ppppppppppppp",
        "bbbbbbbbbbbbb"}},
    {"Checkers", {
        ".............",
        "b.b.b.b.b.b.b",
        ".c.c.c.c.c.c.",
        "g.g.g.g.g.g.g",
        ".y.y.y.y.y.y.",
        "o.o.o.o.o.o.o",
        ".r.r.r.r.r.r."}},
    {"Staircase", {
        "T............",
        "rT...........",
        "orT..........",
        "yorT.........",
        "gyorT........",
        "cgyorT.......",
        "bcgyorT......",
        "pbcgyorTTTTTT"}},
    {"Lantern", {
        "......T......",
        ".....ycy.....",
        "....ycccy....",
        "...yccbccy...",
        "..yccb*bccy..",
        "...yccbccy...",
        "....ycccy....",
        ".....ycy.....",
        "......T......"}},
    {"Picket fence", {
        ".............",
        "g.g.g.g.g.g.g",
        "g.g.g.g.g.g.g",
        "c.c.c.c.c.c.c",
        "c.c.c.c.c.c.c",
        "T#T#T#T#T#T#T"}},
    {"Grin", {
        "...ooooooo...",
        "..ooooooooo..",
        ".oo#ooooo#oo.",
        ".ooooooooooo.",
        ".oo*ooooo*oo.",
        "..oo#####oo..",
        "...ooooooo..."}},
    {"Gate", {
        "rrrrrrrrrrrrr",
        "ooooo*o*ooooo",
        "yyyyyyyyyyyyy",
        "ggggggggggggg",
        ".............",
        "####..#..####"}},
    {"Tide", {
        "b...b...b...b",
        "cb.bcb.bcb.bc",
        "gcbcgcbcgcbcg",
        ".gcg.gcg.gcg.",
        "..g...g...g..",
        "TT.TT.TT.TT.T"}},
    {"Heart", {
        "..rr.....rr..",
        ".rrrr...rrrr.",
        "rrrrrr.rrrrrr",
        "rrrrrrrrrrrrr",
        "prrrrr*rrrrrp",
        ".prrrrrrrrrp.",
        "..prrrrrrrp..",
        "...prrrrrp...",
        "....prrrp....",
        ".....pTp....."}},
    {"Spiral", {
        ".............",
        ".###########.",
        ".#ggggggggg#.",
        ".#g#######g#.",
        ".#g#ccccc#g#.",
        ".#g#c*bcc#g#.",
        ".#g#ccccc#g#.",
        ".#g##...##g#.",
        ".#ggggggggg#.",
        ".###.....###."}},
    {"Fuse", {
        "ccccccccccccc",
        "bbbbbbbbbbbbb",
        "*...........*",
        ".*.........*.",
        "..*.......*..",
        "...*.....*...",
        "....*...*....",
        ".....*.*.....",
        "......*......"}},
    {"Fortress", {
        ".T.T.T.T.T.T.",
        "TTTTTTTTTTTTT",
        "#yyyyyyyyyyy#",
        "#y#########y#",
        "#y#ggggggg#y#",
        "#y#g*ggg*g#y#",
        "#y#ggggggg#y#",
        "#y###...###y#",
        "#yyyyyyyyyyy#",
        "####.....####"}},
    {"Columns", {
        "p.b.c.g.y.o.r",
        "p.b.c.g.y.o.r",
        "p.b.c.g.y.o.r",
        "T.T.T.T.T.T.T",
        "p.b.c.g.y.o.r",
        "p.b.c.g.y.o.r",
        "#.#.#.#.#.#.#"}},
    {"Hourglass", {
        "ggggggggggggg",
        ".ggggggggggg.",
        "..ccccccccc..",
        "...ccTTTcc...",
        "....bb*bb....",
        "...ccTTTcc...",
        "..ccccccccc..",
        ".ggggggggggg.",
        "ggggggggggggg"}},
    {"Confetti", {
        "#...........#",
        "r.o.y.g.c.b.p",
        ".T.T.T.T.T.T.",
        "b.c.*.y.*.c.b",
        ".T.T.T.T.T.T.",
        "p.r.o.y.o.r.p",
        "..#.......#.."}},
};
constexpr int kLevelCount = (int)(sizeof kLevels / sizeof kLevels[0]);

bool decodeCell(char ch, Brick& b)
{
    b = Brick();
    switch (ch) {
    case '.': return true;
    case 'T': b.type = Tough; b.hp = 2; return true;
    case 't': b.type = Tough; b.hp = 1; return true;
    case '#': b.type = Steel; b.hp = 1; return true;
    case '*': b.type = Bomb; b.hp = 1; return true;
    default: break;
    }
    const char* at = ch ? strchr(kColorLetters, ch) : nullptr;
    if (!at) return false;
    b.type = Normal;
    b.hp = 1;
    b.color = (uint8_t)(at - kColorLetters);
    return true;
}

char encodeCell(const Brick& b)
{
    switch (b.type) {
    case Normal: return kColorLetters[b.color % 7];
    case Tough: return b.hp >= 2 ? 'T' : 't';
    case Steel: return '#';
    case Bomb: return '*';
    default: return '.';
    }
}

bool breakable(uint8_t type) { return type == Normal || type == Tough || type == Bomb; }

void reflect(float& dx, float& dy, float nx, float ny)
{
    const float d = dx * nx + dy * ny;
    if (d >= 0) return;
    dx -= 2 * d * nx;
    dy -= 2 * d * ny;
}

void normalize(float& dx, float& dy)
{
    const float l = std::sqrt(dx * dx + dy * dy);
    if (l < 1e-6f) { dx = 0; dy = -1; return; }
    dx /= l;
    dy /= l;
}

void rotate(float& dx, float& dy, float a)
{
    const float c = std::cos(a), s = std::sin(a);
    const float x = dx * c - dy * s, y = dx * s + dy * c;
    dx = x;
    dy = y;
}

float approach(float v, float want, float by)
{
    if (v < want) return std::min(want, v + by);
    return std::max(want, v - by);
}

uint32_t fnv(uint32_t h, const void* p, size_t n)
{
    const unsigned char* c = (const unsigned char*)p;
    for (size_t i = 0; i < n; i++) { h ^= c[i]; h *= 16777619u; }
    return h;
}
template <typename T> uint32_t fnvv(uint32_t h, T v) { return fnv(h, &v, sizeof v); }
} // namespace

int levelCount() { return kLevelCount; }

const Level& level(int i)
{
    i %= kLevelCount;
    if (i < 0) i += kLevelCount;
    return kLevels[i];
}

bool validateLevel(const Level& lv, std::string* why)
{
    auto fail = [&](const char* msg) { if (why) *why = std::string(lv.name ? lv.name : "?") + ": " + msg; return false; };
    Brick g[kRows][kCols];
    int count = 0;
    for (int r = 0; r < kRows; r++) {
        const char* row = lv.rows[r];
        if (!row) continue;
        if ((int)strlen(row) != kCols) return fail("a row isn't 13 cells");
        for (int c = 0; c < kCols; c++) {
            if (!decodeCell(row[c], g[r][c]) || row[c] == 't') return fail("unknown cell letter");
            if (breakable(g[r][c].type)) count++;
        }
    }
    if (count == 0) return fail("no breakable bricks");
    // Flood fill from below the grid through everything that isn't steel
    // (breakable bricks open up once broken). The gap between the grid's top
    // row and the top wall is a corridor joining every top-row cell.
    bool seen[kRows][kCols] = {};
    int stack[kRows * kCols + 1][2];
    int n = 0;
    for (int c = 0; c < kCols; c++)
        if (g[kRows - 1][c].type != Steel) { seen[kRows - 1][c] = true; stack[n][0] = kRows - 1; stack[n][1] = c; n++; }
    bool corridor = false;
    while (n > 0) {
        n--;
        const int r = stack[n][0], c = stack[n][1];
        const int nb[4][2] = {{r - 1, c}, {r + 1, c}, {r, c - 1}, {r, c + 1}};
        for (auto& p : nb) {
            if (p[0] < 0) {
                if (!corridor) {
                    corridor = true;
                    for (int k = 0; k < kCols; k++)
                        if (!seen[0][k] && g[0][k].type != Steel) { seen[0][k] = true; stack[n][0] = 0; stack[n][1] = k; n++; }
                }
                continue;
            }
            if (p[0] >= kRows || p[1] < 0 || p[1] >= kCols) continue;
            if (seen[p[0]][p[1]] || g[p[0]][p[1]].type == Steel) continue;
            seen[p[0]][p[1]] = true;
            stack[n][0] = p[0]; stack[n][1] = p[1]; n++;
        }
    }
    for (int r = 0; r < kRows; r++)
        for (int c = 0; c < kCols; c++)
            if (breakable(g[r][c].type) && !seen[r][c]) return fail("a brick is walled in by steel");
    return true;
}

int insertScore(Score (&table)[kTopScores], const Score& s)
{
    if (s.score <= 0) return -1;
    int at = 0;
    while (at < kTopScores && table[at].score >= s.score) at++;
    if (at >= kTopScores) return -1;
    for (int i = kTopScores - 1; i > at; i--) table[i] = table[i - 1];
    table[at] = s;
    return at;
}

bool sweepRect(float px, float py, float mx, float my, float r, float x0, float y0, float x1, float y1,
               float& t, float& nx, float& ny)
{
    // Already touching: only a hit if moving inwards.
    const float qx = std::clamp(px, x0, x1), qy = std::clamp(py, y0, y1);
    const float ox = px - qx, oy = py - qy, d2 = ox * ox + oy * oy;
    if (d2 < r * r * 0.998f) {
        if (d2 > 1e-8f) {
            const float d = std::sqrt(d2);
            nx = ox / d;
            ny = oy / d;
        } else {   // the centre is inside: out through the nearest face
            const float pen[4] = {px - x0, x1 - px, py - y0, y1 - py};
            const float nn[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
            int k = 0;
            for (int i = 1; i < 4; i++) if (pen[i] < pen[k]) k = i;
            nx = nn[k][0];
            ny = nn[k][1];
        }
        if (mx * nx + my * ny < 0) { t = 0; return true; }
        return false;
    }
    float best = 2, bnx = 0, bny = 0;
    constexpr float kSlack = 1e-4f;
    auto face = [&](float tt, float along, float lo, float hi, float fx, float fy) {
        if (tt < -kSlack || tt > 1 || tt >= best) return;
        if (along < lo || along > hi) return;
        best = std::max(tt, 0.0f);
        bnx = fx;
        bny = fy;
    };
    if (mx > 0) { const float tt = (x0 - r - px) / mx; face(tt, py + my * tt, y0, y1, -1, 0); }
    if (mx < 0) { const float tt = (x1 + r - px) / mx; face(tt, py + my * tt, y0, y1, 1, 0); }
    if (my > 0) { const float tt = (y0 - r - py) / my; face(tt, px + mx * tt, x0, x1, 0, -1); }
    if (my < 0) { const float tt = (y1 + r - py) / my; face(tt, px + mx * tt, x0, x1, 0, 1); }
    const float a = mx * mx + my * my;
    if (a > 1e-12f) {
        const float cs[4][2] = {{x0, y0}, {x1, y0}, {x0, y1}, {x1, y1}};
        for (auto& c : cs) {
            const float wx = px - c[0], wy = py - c[1];
            const float b = 2 * (mx * wx + my * wy);
            if (b >= 0) continue;   // moving away
            const float cc = wx * wx + wy * wy - r * r;
            const float disc = b * b - 4 * a * cc;
            if (disc < 0) continue;
            const float tt = (-b - std::sqrt(disc)) / (2 * a);
            if (tt < -kSlack || tt > 1 || tt >= best) continue;
            const float hx = px + mx * tt - c[0], hy = py + my * tt - c[1];
            const float hl = std::sqrt(hx * hx + hy * hy);
            if (hl < 1e-6f) continue;
            best = std::max(tt, 0.0f);
            bnx = hx / hl;
            bny = hy / hl;
        }
    }
    if (best > 1) return false;
    t = best;
    nx = bnx;
    ny = bny;
    return true;
}

void paddleBounce(float offset, float w, float& dx, float& dy)
{
    const float f = std::clamp(offset / (w * 0.5f), -1.0f, 1.0f);
    const float a = f * kMaxBounceDeg * kPi / 180.0f;
    dx = std::sin(a);
    dy = -std::cos(a);
}

// --- Game ---------------------------------------------------------------------

float Game::baseSpeed(int levelIndex)
{
    const int lap = levelIndex / kLevelCount;
    return std::min(150.0f + std::min(levelIndex, kLevelCount) * 3.0f + lap * 12.0f, 230.0f);
}

float Game::maxSpeed(int levelIndex) { return std::min(baseSpeed(levelIndex) + 95.0f, 330.0f); }

bool Game::cellRect(int row, int col, float& x0, float& y0, float& x1, float& y1)
{
    if (row < 0 || row >= kRows || col < 0 || col >= kCols) return false;
    x0 = kGridX + col * kBrickW;
    y0 = kGridY + row * kBrickH;
    x1 = x0 + kBrickW;
    y1 = y0 + kBrickH;
    return true;
}

void Game::newGame(uint32_t seed)
{
    rng.seed(seed);
    score = 0;
    lives = kStartLives;
    startLevel(0);
}

void Game::startLevel(int index)
{
    levelIndex = std::max(0, index);
    const Level& lv = level(levelIndex);
    for (int r = 0; r < kRows; r++)
        for (int c = 0; c < kCols; c++) {
            grid[r][c] = Brick();
            if (lv.rows[r]) decodeCell(lv.rows[r][c], grid[r][c]);
        }
    countBreakable();
    paddleX = (kLeft + kRight) * 0.5f;
    serve();
}

void Game::countBreakable()
{
    breakable_ = 0;
    for (auto& row : grid)
        for (auto& b : row)
            if (breakable(b.type)) breakable_++;
}

void Game::serve()
{
    clearBalls();
    for (auto& d : drops) d.active = false;
    wideT_ = slowT_ = catchT_ = 0;
    paddleW = kPaddleW;
    paddleV = 0;
    paddleX = std::clamp(paddleX, kLeft + paddleW * 0.5f, kRight - paddleW * 0.5f);
    speed_ = baseSpeed(levelIndex);
    steps = 0;
    Ball* b = addBall(paddleX, kPaddleY - kBallR, 0, -1);
    b->stuck = true;
    // Off centre, so the first shot isn't straight up.
    const float off = 4.0f + rng.unit() * 6.0f;
    b->stuckOff = (rng.next() & 1) ? off : -off;
    b->x = paddleX + b->stuckOff;
    phase = Phase::Serve;
}

void Game::clearBalls()
{
    for (auto& b : balls) b = Ball();
}

Ball* Game::addBall(float x, float y, float dx, float dy)
{
    for (auto& b : balls) {
        if (b.active) continue;
        b = Ball();
        b.active = true;
        b.x = x;
        b.y = y;
        b.dx = dx;
        b.dy = dy;
        normalize(b.dx, b.dy);
        return &b;
    }
    return nullptr;
}

Drop* Game::addDrop(Power kind, float x, float y)
{
    for (auto& d : drops) {
        if (d.active) continue;
        d.active = true;
        d.kind = kind;
        d.x = x;
        d.y = y;
        return &d;
    }
    return nullptr;
}

int Game::activeBalls() const
{
    int n = 0;
    for (auto& b : balls) n += b.active;
    return n;
}

void Game::emit(Ev type, float x, float y, uint8_t a, uint8_t b)
{
    if (eventCount_ >= kMaxEvents) return;
    Event& e = events_[eventCount_++];
    e.type = type;
    e.x = x;
    e.y = y;
    e.a = a;
    e.b = b;
}

int Game::takeEvents(Event* out, int max)
{
    const int n = std::min(max, eventCount_);
    for (int i = 0; i < n; i++) out[i] = events_[i];
    eventCount_ = 0;
    return n;
}

void Game::launch(Ball& b)
{
    paddleBounce(b.stuckOff, paddleW, b.dx, b.dy);
    b.stuck = false;
    b.stuckTime = 0;
    b.y = kPaddleY - kBallR - 0.05f;
    if (phase == Phase::Serve) phase = Phase::Play;
    emit(Ev::Launch, b.x, b.y);
}

void Game::applyPower(Power p)
{
    switch (p) {
    case Power::Wide: wideT_ = kWideSec; break;
    case Power::Slow: slowT_ = kSlowSec; break;
    case Power::Catch: catchT_ = kCatchSec; break;
    case Power::Life: lives = std::min(kMaxLives, lives + 1); break;
    case Power::Multi: {
        Ball* src = nullptr;
        for (auto& b : balls)
            if (b.active && (!src || (src->stuck && !b.stuck))) src = &b;
        if (!src) break;
        if (src->stuck) launch(*src);
        const Ball s = *src;
        for (float a : {0.38f, -0.38f}) {
            float dx = s.dx, dy = s.dy;
            rotate(dx, dy, a);
            if (std::fabs(dy) < kMinVertical) dy = dy < 0 ? -kMinVertical : kMinVertical;
            addBall(s.x, s.y, dx, dy);
        }
        break;
    }
    default: break;
    }
}

void Game::maybeDrop(float x, float y)
{
    if (rng.below(100) >= kDropChance) return;
    static const int kWeights[(int)Power::Count] = {26, 22, 20, 22, 10};
    int roll = rng.below(100), k = 0;
    while (k < (int)Power::Count - 1 && roll >= kWeights[k]) roll -= kWeights[k++];
    Power p = (Power)k;
    if (p == Power::Life && lives >= kMaxLives) p = Power::Wide;
    addDrop(p, x, y);
}

void Game::breakBrick(int row, int col)
{
    Brick& b = grid[row][col];
    if (!breakable(b.type)) return;
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    cellRect(row, col, x0, y0, x1, y1);
    const uint8_t type = b.type, color = b.color;
    score += type == Tough ? 30 : type == Bomb ? 20 : 10;
    b = Brick();
    breakable_--;
    speed_ = std::min(maxSpeed(levelIndex), speed_ + 0.4f);
    emit(Ev::BrickBreak, (x0 + x1) * 0.5f, (y0 + y1) * 0.5f, type, color);
    if (type != Bomb) maybeDrop((x0 + x1) * 0.5f, (y0 + y1) * 0.5f);
}

void Game::explode(int row, int col)
{
    // Bombs set off bombs next to them: a small stack of pending blasts.
    int pending[kRows * kCols][2];
    int n = 0;
    pending[n][0] = row; pending[n][1] = col; n++;
    while (n > 0) {
        n--;
        const int r = pending[n][0], c = pending[n][1];
        if (grid[r][c].type != Bomb) continue;
        float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        cellRect(r, c, x0, y0, x1, y1);
        breakBrick(r, c);
        emit(Ev::Explode, (x0 + x1) * 0.5f, (y0 + y1) * 0.5f);
        for (int dr = -1; dr <= 1; dr++)
            for (int dc = -1; dc <= 1; dc++) {
                const int rr = r + dr, cc = c + dc;
                if (rr < 0 || rr >= kRows || cc < 0 || cc >= kCols) continue;
                Brick& nb = grid[rr][cc];
                if (nb.type == Bomb) { if (n < kRows * kCols) { pending[n][0] = rr; pending[n][1] = cc; n++; } }
                else if (nb.type == Normal || nb.type == Tough) breakBrick(rr, cc);
            }
    }
}

void Game::hitBrick(int row, int col, bool)
{
    Brick& b = grid[row][col];
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    cellRect(row, col, x0, y0, x1, y1);
    switch (b.type) {
    case Steel: emit(Ev::Steel, (x0 + x1) * 0.5f, (y0 + y1) * 0.5f, Steel); break;
    case Tough:
        if (b.hp > 1) {
            b.hp--;
            score += 5;
            emit(Ev::BrickHit, (x0 + x1) * 0.5f, (y0 + y1) * 0.5f, Tough);
        } else {
            breakBrick(row, col);
        }
        break;
    case Bomb: explode(row, col); break;
    case Normal: breakBrick(row, col); break;
    default: break;
    }
    if (breakable_ == 0 && phase == Phase::Play) {
        phase = Phase::Cleared;
        score += 100 + 25 * std::min(levelIndex, 20);
        emit(Ev::LevelClear, kFieldW * 0.5f, kFieldH * 0.5f);
    }
}

void Game::bounced(Ball& b, bool useful)
{
    if (useful) {
        b.dull = 0;
    } else if (++b.dull >= kDullLimit) {
        // Going round the same loop off walls and steel: turn it a little.
        rotate(b.dx, b.dy, (rng.next() & 1) ? 0.14f : -0.14f);
        b.dull = 0;
    }
    if (std::fabs(b.dy) < kMinVertical) {
        b.dy = b.dy < 0 ? -kMinVertical : b.dy > 0 ? kMinVertical : -kMinVertical;
        const float sx = b.dx < 0 ? -1.0f : 1.0f;
        b.dx = sx * std::sqrt(1 - b.dy * b.dy);
    }
    normalize(b.dx, b.dy);
}

void Game::moveBall(Ball& b, float dt)
{
    float remaining = 1;
    const float dist = speed_ * speedScale() * dt;
    for (int iter = 0; iter < 8 && remaining > 1e-5f; iter++) {
        const float mx = b.dx * dist * remaining, my = b.dy * dist * remaining;
        float best = 2, nx = 0, ny = 0;
        enum { None, WallL, WallR, WallT, Paddle, BrickHit } what = None;
        int hr = -1, hc = -1;

        // Walls (inner faces).
        if (mx < 0) {
            const float tt = b.x - kBallR <= kLeft ? 0 : (kLeft + kBallR - b.x) / mx;
            if (tt <= 1 && tt < best) { best = tt; nx = 1; ny = 0; what = WallL; }
        } else if (mx > 0) {
            const float tt = b.x + kBallR >= kRight ? 0 : (kRight - kBallR - b.x) / mx;
            if (tt <= 1 && tt < best) { best = tt; nx = -1; ny = 0; what = WallR; }
        }
        if (my < 0) {
            const float tt = b.y - kBallR <= kTop ? 0 : (kTop + kBallR - b.y) / my;
            if (tt <= 1 && tt < best) { best = tt; nx = 0; ny = 1; what = WallT; }
        }

        // Bricks under the swept box.
        const float sx0 = std::min(b.x, b.x + mx) - kBallR, sx1 = std::max(b.x, b.x + mx) + kBallR;
        const float sy0 = std::min(b.y, b.y + my) - kBallR, sy1 = std::max(b.y, b.y + my) + kBallR;
        const int c0 = std::max(0, (int)std::floor((sx0 - kGridX) / kBrickW));
        const int c1 = std::min(kCols - 1, (int)std::floor((sx1 - kGridX) / kBrickW));
        const int r0 = std::max(0, (int)std::floor((sy0 - kGridY) / kBrickH));
        const int r1 = std::min(kRows - 1, (int)std::floor((sy1 - kGridY) / kBrickH));
        for (int r = r0; r <= r1; r++)
            for (int c = c0; c <= c1; c++) {
                if (grid[r][c].type == Empty) continue;
                float x0, y0, x1, y1, tt, tnx, tny;
                cellRect(r, c, x0, y0, x1, y1);
                if (sweepRect(b.x, b.y, mx, my, kBallR, x0, y0, x1, y1, tt, tnx, tny) && tt < best) {
                    best = tt; nx = tnx; ny = tny; what = BrickHit; hr = r; hc = c;
                }
            }

        // Paddle.
        {
            float tt, tnx, tny;
            const float px0 = paddleX - paddleW * 0.5f, px1 = paddleX + paddleW * 0.5f;
            if (sweepRect(b.x, b.y, mx, my, kBallR, px0, kPaddleY, px1, kPaddleY + kPaddleH, tt, tnx, tny) && tt < best) {
                best = tt; nx = tnx; ny = tny; what = Paddle;
            }
        }

        if (what == None) {
            b.x += mx;
            b.y += my;
            break;
        }
        best = std::clamp(best, 0.0f, 1.0f);
        b.x += mx * best;
        b.y += my * best;
        remaining *= 1 - best;
        // Rest a hair off the surface so the next sweep starts outside it.
        b.x += nx * 0.01f;
        b.y += ny * 0.01f;

        switch (what) {
        case WallL: case WallR: case WallT:
            reflect(b.dx, b.dy, nx, ny);
            emit(Ev::Wall, b.x, b.y);
            bounced(b, false);
            break;
        case BrickHit: {
            const bool steel = grid[hr][hc].type == Steel;
            reflect(b.dx, b.dy, nx, ny);
            hitBrick(hr, hc, false);
            bounced(b, !steel);
            if (phase == Phase::Cleared) return;
            break;
        }
        case Paddle:
            if (ny < -0.35f && b.dy > 0) {   // the top (or a top corner): aimed
                const float off = b.x - paddleX;
                if (catchT_ > 0) {
                    b.stuck = true;
                    b.stuckOff = std::clamp(off, -paddleW * 0.5f, paddleW * 0.5f);
                    b.stuckTime = 0;
                    b.y = kPaddleY - kBallR - 0.05f;
                    emit(Ev::Paddle, b.x, b.y, 1);
                    return;
                }
                paddleBounce(off, paddleW, b.dx, b.dy);
                speed_ = std::min(maxSpeed(levelIndex), speed_ + 2.0f);
                emit(Ev::Paddle, b.x, b.y);
                bounced(b, false);
                b.dull = std::max(0, b.dull - 1);   // the paddle neither feeds nor clears a loop
            } else {
                reflect(b.dx, b.dy, nx, ny);
                emit(Ev::Wall, b.x, b.y);
                bounced(b, false);
            }
            break;
        default: break;
        }
    }
    // Belt and braces: never leave the field through a wall.
    b.x = std::clamp(b.x, kLeft + kBallR, kRight - kBallR);
    if (b.y < kTop + kBallR) b.y = kTop + kBallR;
}

void Game::movePaddle(const Controls& c)
{
    const float before = paddleX;
    const float want = wideT_ > 0 ? kPaddleWide : kPaddleW;
    paddleW = approach(paddleW, want, 160 * kStep);
    const float lo = kLeft + paddleW * 0.5f, hi = kRight - paddleW * 0.5f;
    if (c.target >= 0) {
        const float goal = std::clamp(c.target, lo, hi);
        paddleX = approach(paddleX, goal, kTouchSpeed * kStep);
        paddleV = (paddleX - before) / kStep;
    } else {
        const float wantV = std::clamp(c.axis, -1.0f, 1.0f) * kStickSpeed;
        const bool braking = std::fabs(wantV) < std::fabs(paddleV) || wantV * paddleV < 0;
        paddleV = approach(paddleV, wantV, (braking ? kStickBrake : kStickAccel) * kStep);
        paddleX += paddleV * kStep;
    }
    if (paddleX < lo) { paddleX = lo; if (c.target < 0) paddleV = std::max(paddleV, 0.0f); }
    if (paddleX > hi) { paddleX = hi; if (c.target < 0) paddleV = std::min(paddleV, 0.0f); }
}

void Game::stepDrops()
{
    const float px0 = paddleX - paddleW * 0.5f, px1 = paddleX + paddleW * 0.5f;
    for (auto& d : drops) {
        if (!d.active) continue;
        d.y += kDropSpeed * kStep;
        if (d.y + kDropH * 0.5f >= kPaddleY && d.y - kDropH * 0.5f <= kPaddleY + kPaddleH &&
            d.x + kDropW * 0.5f >= px0 && d.x - kDropW * 0.5f <= px1) {
            d.active = false;
            score += 25;
            applyPower(d.kind);
            emit(Ev::PowerCatch, d.x, d.y, (uint8_t)d.kind);
        } else if (d.y - kDropH * 0.5f > kFieldH) {
            d.active = false;
        }
    }
}

void Game::loseBall()
{
    lives--;
    emit(Ev::LifeLost, paddleX, kPaddleY);
    if (lives <= 0) {
        lives = 0;
        phase = Phase::Over;
        clearBalls();
        for (auto& d : drops) d.active = false;
        emit(Ev::GameOver, kFieldW * 0.5f, kFieldH * 0.5f);
        return;
    }
    serve();
}

void Game::step(const Controls& c)
{
    if (phase == Phase::Cleared || phase == Phase::Over) return;
    steps++;
    movePaddle(c);
    bool launched = false;
    for (auto& b : balls) {
        if (!b.active || !b.stuck) continue;
        b.x = std::clamp(paddleX + b.stuckOff, kLeft + kBallR, kRight - kBallR);
        b.y = kPaddleY - kBallR - 0.05f;
        b.stuckTime += kStep;
        const bool autoRelease = phase == Phase::Play && b.stuckTime >= kCatchHold;
        if ((c.launch && !launched) || autoRelease) {
            launch(b);
            if (c.launch) launched = true;   // one press releases every caught ball...
        }
    }
    if (launched)   // ...together
        for (auto& b : balls)
            if (b.active && b.stuck) launch(b);
    if (phase == Phase::Serve) return;

    if (wideT_ > 0) wideT_ = std::max(0.0f, wideT_ - kStep);
    if (slowT_ > 0) slowT_ = std::max(0.0f, slowT_ - kStep);
    if (catchT_ > 0) catchT_ = std::max(0.0f, catchT_ - kStep);

    for (auto& b : balls) {
        if (!b.active || b.stuck) continue;
        moveBall(b, kStep);
        if (phase == Phase::Cleared) return;
        if (b.y - kBallR > kFieldH) {
            b.active = false;
            emit(Ev::BallLost, b.x, kFieldH);
        }
    }
    stepDrops();
    if (activeBalls() == 0) loseBall();
}

std::string Game::save() const
{
    char head[96];
    snprintf(head, sizeof head, "BRK1 %d %d %d %u ", levelIndex, score, lives, (unsigned)rng.s);
    std::string out = head;
    for (auto& row : grid)
        for (auto& b : row) out += encodeCell(b);
    return out;
}

bool Game::load(const std::string& text)
{
    int lv = 0, sc = 0, li = 0, used = 0;
    unsigned rs = 0;
    if (sscanf(text.c_str(), "BRK1 %d %d %d %u %n", &lv, &sc, &li, &rs, &used) != 4 || used <= 0) return false;
    if (lv < 0 || lv > 100000 || sc < 0 || li < 1 || li > kMaxLives) return false;
    if (text.size() < (size_t)used + kRows * kCols) return false;
    Brick g[kRows][kCols];
    int count = 0;
    for (int r = 0; r < kRows; r++)
        for (int c = 0; c < kCols; c++) {
            if (!decodeCell(text[used + r * kCols + c], g[r][c])) return false;
            if (breakable(g[r][c].type)) count++;
        }
    if (count == 0) return false;   // nothing left to play: start the level afresh instead
    levelIndex = lv;
    score = sc;
    lives = li;
    rng.s = rs ? rs : 0x9E3779B9u;
    memcpy(grid, g, sizeof grid);
    countBreakable();
    paddleX = (kLeft + kRight) * 0.5f;
    serve();
    rng.s = rs ? rs : 0x9E3779B9u;   // as saved, so saving again gives the same text
    return true;
}

uint32_t Game::hash() const
{
    uint32_t h = 2166136261u;
    h = fnvv(h, (int)phase);
    h = fnvv(h, levelIndex); h = fnvv(h, score); h = fnvv(h, lives); h = fnvv(h, steps);
    for (auto& row : grid) for (auto& b : row) { h = fnvv(h, b.type); h = fnvv(h, b.hp); }
    for (auto& b : balls) {
        h = fnvv(h, b.active); h = fnvv(h, b.stuck);
        h = fnvv(h, b.x); h = fnvv(h, b.y); h = fnvv(h, b.dx); h = fnvv(h, b.dy);
    }
    for (auto& d : drops) { h = fnvv(h, d.active); h = fnvv(h, (int)d.kind); h = fnvv(h, d.x); h = fnvv(h, d.y); }
    h = fnvv(h, paddleX); h = fnvv(h, paddleW); h = fnvv(h, speed_);
    h = fnvv(h, wideT_); h = fnvv(h, slowT_); h = fnvv(h, catchT_); h = fnvv(h, rng.s);
    return h;
}

games::Hub hubSummary(const Game* playing, int bestScore, int bestLevel, int played)
{
    games::Hub h;
    if (playing)
        h.status = "Level " + std::to_string(playing->levelIndex + 1) + " in progress \u00B7 " + games::hubNumber(playing->score);
    else if (bestScore > 0) h.status = "Best " + games::hubNumber(bestScore);
    else h.status = "Not played yet";
    if (bestScore > 0) h.lines.push_back("Best score " + games::hubNumber(bestScore));
    if (bestLevel > 0) h.lines.push_back("Furthest level " + std::to_string(bestLevel));
    if (played > 0) h.lines.push_back(games::hubCount(played, "game", "games") + " played");
    if (playing)
        h.lines.push_back("Game in progress: level " + std::to_string(playing->levelIndex + 1) + ", " +
                          games::hubCount(playing->score, "point", "points"));
    return h;
}

} // namespace bricks
