#pragma once
// Mines: clear a field without digging up a mine (rules in MinesLogic.hpp).
// Sizes: Beginner 9x9 (10 mines), Intermediate 16x16 (40) and Large 24x16
// (72). Fields bigger than the touch screen scroll (drag them); the top
// screen shows the whole field with the part on the touch screen outlined,
// plus the mines left, the time and the best times.
//
// Touch: tap to dig, hold to flag (or hold L while tapping, or switch the
// Dig/Flag control to Flag), tap a number whose flags are all placed to dig
// around it. Buttons: D-Pad / Circle Pad cursor, A dig, X flag, Y dig around
// a number, R Dig/Flag, SELECT new game, B back.
//
// The game in progress, best times and games won per size are kept in
// games/mines.json.

#include <3ds.h>

#include "core/Scene.hpp"
#include "games/MinesLogic.hpp"
#include "ui/Widgets.hpp"

class MinesScene : public Scene {
public:
    MinesScene();
    ~MinesScene() override;

    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return "Mines"; }

private:
    static void aptHookCb(APT_HookType hook, void* self);
    void load();
    void save();

    void newGame(int sizeId);
    void askNewGame(App& app);
    void act(App& app, int x, int y, int how);   // 0 dig, 1 flag, 2 chord
    void finished(mines::Board::Result r);

    float cellPx() const;
    float fieldW() const { return board_.width() * cellPx(); }
    float fieldH() const { return board_.height() * cellPx(); }
    float originX() const;
    float originY() const;
    void clampCamera();
    void showCursor();     // scroll so the cursor is in view
    bool cellAt(int px, int py, int& x, int& y) const;

    void drawCell(Gfx& g, int x, int y, float px, float py, float s, bool pressed);
    void drawMap(Gfx& g);

    mines::Board board_;
    int sizeId_ = mines::Beginner;
    double best_[mines::kSizes] = {};
    int won_[mines::kSizes] = {};
    int played_[mines::kSizes] = {};
    bool newBest_ = false;

    bool flagMode_ = false;
    int curX_ = 0, curY_ = 0;
    bool cursorShown_ = false;
    float camX_ = 0, camY_ = 0;
    float dragCamX_ = 0, dragCamY_ = 0;
    bool fieldTouch_ = false;   // the current touch began on the field
    int pressX_ = -1, pressY_ = -1;   // cell drawn pressed under the stylus
    float endFlash_ = 0;

    int pressed_ = -1;
    bool demo_ = false;          // debug sample game: never saved
    BackButton back_;
    aptHookCookie hook_;
};
