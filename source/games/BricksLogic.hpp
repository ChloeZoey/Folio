#pragma once
// Bricks: the rules and physics of the brick-breaker game, with no 3DS
// dependencies (host-tested in tests/bricks_test.cpp).
//
// The simulation runs in fixed steps of kStep (120 Hz) whatever the frame
// rate, in top-screen pixels: the field is 400 x 240 with walls on the left,
// right and top; the ball is lost through the bottom. The ball is swept
// against walls, bricks and the paddle every step (a moving circle against
// rounded rectangles), so it can't pass through anything at any speed.
// Everything random comes from the game's own seeded generator: the same
// seed and the same Controls each step give the same game (replays, tests).

#include <cstdint>
#include <string>

#include "games/GameHub.hpp"

namespace bricks {

// --- field geometry (pixels) --------------------------------------------------
constexpr float kFieldW = 400, kFieldH = 240;
constexpr float kLeft = 18, kRight = 382, kTop = 12;   // inner faces of the walls
constexpr int kCols = 13, kRows = 10;
constexpr float kBrickW = 28, kBrickH = 12;
constexpr float kGridX = kLeft, kGridY = 32;          // top-left of the brick grid
constexpr float kPaddleY = 222, kPaddleH = 7;          // top of the paddle
constexpr float kPaddleW = 48, kPaddleWide = 76;
constexpr float kBallR = 3;
constexpr float kDropW = 22, kDropH = 11;             // falling power-up capsule
constexpr float kStep = 1.0f / 120.0f;
constexpr int kMaxBalls = 6, kMaxDrops = 6, kMaxEvents = 64;
constexpr int kMaxLives = 9, kStartLives = 3;
constexpr float kMaxBounceDeg = 62;   // off the paddle's very end
constexpr float kMinVertical = 0.26f; // |dir.y| at least this (about 15 degrees off horizontal)

enum CellType : uint8_t { Empty, Normal, Tough, Steel, Bomb };

struct Brick {
    uint8_t type = Empty;
    uint8_t hp = 0;      // hits left (Tough: 2, then 1 once cracked)
    uint8_t color = 0;   // Normal: palette index 0..6
};

enum class Power : uint8_t { Wide, Multi, Slow, Catch, Life, Count };

struct Ball {
    bool active = false;
    bool stuck = false;     // riding on the paddle (serve or Catch)
    float x = 0, y = 0;
    float dx = 0, dy = -1;  // unit direction
    float stuckOff = 0;     // x offset from the paddle centre while stuck
    float stuckTime = 0;    // seconds stuck (Catch releases by itself)
    int dull = 0;           // wall/steel bounces since it last broke a brick
};

struct Drop {
    bool active = false;
    Power kind = Power::Wide;
    float x = 0, y = 0;     // centre
};

// One step's input. `axis` is the Circle Pad / D-Pad (-1..1, accelerates
// the paddle); `target` >= 0 is where the stylus wants the paddle's centre
// (wins over `axis`); `launch` serves or releases a caught ball.
struct Controls {
    float axis = 0;
    float target = -1;
    bool launch = false;
};

// Things that happened during a step, for sounds and particles.
enum class Ev : uint8_t {
    Wall, Paddle, Steel, BrickHit, BrickBreak, Explode, PowerCatch, BallLost, LifeLost, LevelClear, GameOver, Launch
};
struct Event {
    Ev type;
    uint8_t a = 0;    // BrickBreak/BrickHit: brick type; PowerCatch: Power
    uint8_t b = 0;    // BrickBreak: colour
    float x = 0, y = 0;
};

enum class Phase : uint8_t { Serve, Play, Cleared, Over };

// --- levels ---------------------------------------------------------------------
// Each level is kRows strings of kCols cells (missing rows are empty):
//   .  empty           r o y g c b p  normal brick in that colour
//   T  tough (2 hits)  #  steel (unbreakable)  *  bomb (clears its neighbours)
// The same letters (plus t, a cracked tough brick) are used in saves.
struct Level {
    const char* name;
    const char* rows[kRows];
};
int levelCount();
const Level& level(int i);   // i wraps around the list
// Checks a level: sizes and letters, at least one breakable brick, and every
// breakable brick reachable by the ball (not walled in by steel). On failure
// `why` says what is wrong.
bool validateLevel(const Level& lv, std::string* why = nullptr);

// --- high scores --------------------------------------------------------------
constexpr int kTopScores = 5;
struct Score {
    int score = 0;
    int level = 0;   // 1-based, the level reached
    int date = 0;    // yyyymmdd
};
// Inserts s into a table sorted best first (ties: the earlier one stays
// ahead); returns its rank 0..4 or -1 if it didn't make it (score 0 never does).
int insertScore(Score (&table)[kTopScores], const Score& s);

// --- deterministic random numbers -----------------------------------------------
struct Rng {
    uint32_t s = 0x9E3779B9u;
    void seed(uint32_t v) { s = v ? v : 0x9E3779B9u; }
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    int below(int n) { return (int)(next() % (uint32_t)n); }
    float unit() { return (next() >> 8) * (1.0f / 16777216.0f); }   // [0, 1)
};

// --- geometry helpers (exposed for tests) ----------------------------------------
// Earliest time t in [0, 1] at which a circle of radius r moving from (px, py)
// by (mx, my) touches the rectangle [x0, x1] x [y0, y1]; the contact normal
// points from the rectangle to the circle. Already overlapping (moving
// inwards): t = 0. Returns false if it doesn't touch during the move.
bool sweepRect(float px, float py, float mx, float my, float r, float x0, float y0, float x1, float y1,
               float& t, float& nx, float& ny);
// Unit direction off the paddle for a ball hitting it `offset` pixels right
// of its centre (paddle width w): straight up in the middle, up to
// kMaxBounceDeg towards the ends.
void paddleBounce(float offset, float w, float& dx, float& dy);

// --- the game -------------------------------------------------------------------
class Game {
public:
    void newGame(uint32_t seed);
    void startLevel(int index);    // loads level `index` (0-based) and serves
    void nextLevel() { startLevel(levelIndex + 1); }
    void step(const Controls& c);  // advances kStep seconds

    // Saves level, bricks, score, lives and the random state (not the balls:
    // a loaded game starts with a serve). load() returns false on bad text.
    std::string save() const;
    bool load(const std::string& text);
    uint32_t hash() const;         // of the whole state, for replay tests

    // Events since the last call (oldest first); the queue is then emptied.
    int takeEvents(Event* out, int max);

    // Seconds left on each timed power (0 = off).
    float wideTime() const { return wideT_; }
    float slowTime() const { return slowT_; }
    float catchTime() const { return catchT_; }
    float speed() const { return speed_; }
    float speedScale() const { return slowT_ > 0 ? 0.65f : 1.0f; }
    int activeBalls() const;
    int bricksLeft() const { return breakable_; }

    // For tests and the demo screen.
    void setSpeed(float s) { speed_ = s; }
    Ball* addBall(float x, float y, float dx, float dy);   // null if full
    Drop* addDrop(Power kind, float x, float y);
    void applyPower(Power p);
    void clearBalls();

    Phase phase = Phase::Serve;
    int levelIndex = 0;       // 0-based; levels repeat, a little faster each lap
    int score = 0;
    int lives = kStartLives;
    Brick grid[kRows][kCols];
    Ball balls[kMaxBalls];
    Drop drops[kMaxDrops];
    float paddleX = (kLeft + kRight) * 0.5f;
    float paddleW = kPaddleW;
    float paddleV = 0;        // pixels/second (stick control)
    Rng rng;
    int steps = 0;            // steps since the level started

    static float baseSpeed(int levelIndex);
    static float maxSpeed(int levelIndex);
    static bool cellRect(int row, int col, float& x0, float& y0, float& x1, float& y1);

private:
    void serve();
    void movePaddle(const Controls& c);
    void moveBall(Ball& b, float dt);
    void stepDrops();
    void hitBrick(int row, int col, bool blast);
    void explode(int row, int col);
    void breakBrick(int row, int col);
    void maybeDrop(float x, float y);
    void bounced(Ball& b, bool useful);
    void launch(Ball& b);
    void loseBall();
    void emit(Ev type, float x, float y, uint8_t a = 0, uint8_t b = 0);
    void countBreakable();

    float speed_ = 150;
    float wideT_ = 0, slowT_ = 0, catchT_ = 0;
    int breakable_ = 0;
    Event events_[kMaxEvents];
    int eventCount_ = 0;
};

// The Games hub's summary: `playing` is the game in progress (null if none),
// then the best score, the furthest level reached (1-based) and games played.
games::Hub hubSummary(const Game* playing, int bestScore, int bestLevel, int played);

} // namespace bricks
