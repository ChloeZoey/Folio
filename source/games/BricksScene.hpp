#pragma once
// Bricks: a brick-breaker game. The field is on the top screen; the bottom
// screen shows the score, lives and level, a pause button and the touch
// strip. The rules and physics are in BricksLogic (host-tested).
//
// Controls: Circle Pad / D-Pad move the paddle (it speeds up as you hold),
// or slide the stylus anywhere on the bottom screen (the paddle follows it,
// the screen's width mapped across the field). A or a tap launches the ball
// (and lets go of a caught one). START, SELECT or the pause button pause;
// B pauses during play and leaves from the pause menu or a serve.
//
// Saved in games/bricks.json: the game in progress (level, bricks, score,
// lives: it carries on with a serve next time), the top five scores and a
// few totals. Saved on leaving, at every new level, and on HOME and sleep.

#include <3ds.h>

#include "core/Scene.hpp"
#include "games/BricksLogic.hpp"
#include "ui/Widgets.hpp"

class BricksScene : public Scene {
public:
    BricksScene();
    ~BricksScene() override;

    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return "Bricks"; }
    bool handlesStart() const override { return true; }
    bool showsStatusBar() const override { return false; }
    bool usesFocus() const override { return mode_ != Mode::Play; }

    // Debug screens (source/core/DebugOpen.cpp): nothing is saved.
    void debugDemo();     // mid-level: a ball in flight, a capsule falling, sparks
    void debugAuto();     // plays itself (frame-time check)
    void debugPause();
    void debugScores();

private:
    enum class Mode { Play, Paused, Scores };

    void load();
    void save();
    void newGame();
    void pause();
    void resume();
    void handleEvents();
    void gameOver();
    void spawnParticles(float x, float y, u32 color, int n, float power);
    void stepParticles(float dt);
    float paddleTarget(float touchX) const;   // touch x -> paddle centre

    void drawField(Gfx& g);
    void drawBrick(Gfx& g, int row, int col);
    void drawDrop(Gfx& g, const bricks::Drop& d);
    void drawCard(Gfx& g, const char* title, const char* line1, const char* line2);
    void drawScores(Gfx& g);
    void drawStats(Gfx& g);
    void drawStrip(Gfx& g);

    static void aptHookCb(APT_HookType hook, void* param);

    bricks::Game game_;
    bricks::Score scores_[bricks::kTopScores];
    int gamesPlayed_ = 0;
    int bestLevel_ = 0;
    Mode mode_ = Mode::Play;
    Mode beforeScores_ = Mode::Play;

    float acc_ = 0;           // simulation time not yet stepped
    float touchX_ = -1;       // smoothed stylus x, -1 when not touching
    bool touchMoves_ = false; // the current touch steers the paddle
    float bannerT_ = 0;       // level name / "cleared" banner
    float clearedT_ = 0;      // time since the level was cleared
    int lastRank_ = -1;       // place in the table of the game just ended
    bool overHandled_ = false;
    float sfxCool_ = 0;       // keeps paddle/wall blips from stacking up
    bool noSave_ = false;     // debug screens
    bool autoplay_ = false;
    bool frozen_ = false;     // debug: the demo stands still for its screenshot
    volatile bool awayPause_ = false;   // set from the APT hook

    struct Particle { float x, y, vx, vy, life; u32 color; };
    static constexpr int kMaxParticles = 96;
    Particle parts_[kMaxParticles];
    int partCount_ = 0;

    BackButton back_;
    int pressed_ = -1;
    bool pauseHeld_ = false;
    aptHookCookie hook_;
};
