#pragma once
// Solitaire (Klondike), played on the touch screen.
//
// Touch: drag a card, or a run of cards, onto another pile; tap a card to
// send it where it fits best (a foundation first); hold a card to send it up
// to a foundation; tap the stock to turn cards (with it empty, to turn the
// waste back over). Buttons: the D-pad moves a cursor between piles (up/down
// in a column picks how many cards), A picks up and puts down, X sends the
// card to its best place, Y turns the stock, L undoes, R finishes the game
// once every card is face up, SELECT opens the menu.
//
// Turn 1 or 3 cards, unlimited undo (the last 200 steps are kept), scoring,
// time and moves, and statistics. The game in progress is saved in
// games/solitaire.json when leaving, on HOME/sleep and every half minute of
// play, and comes back next time.

#include <3ds.h>

#include "core/Scene.hpp"
#include "games/SolitaireLogic.hpp"
#include "ui/Widgets.hpp"

class SolitaireScene : public Scene {
public:
    SolitaireScene();
    ~SolitaireScene() override;

    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return "Solitaire"; }

    // The hub's summary of the saved game ("In progress", "Won 3 of 7").
    static bool hasGameInProgress();

private:
    struct Stats {
        int played = 0, won = 0, bestTime = 0, bestScore = 0, streak = 0, bestStreak = 0;
    };
    struct Spark {
        float x, y, vx, vy, life;
        u8 suit;
        u32 color;
    };
    static constexpr int kSparks = 72;

    void load();
    void save();
    void newGame(int draw);
    void askNewGame(App& app, int draw);
    void menu(App& app);
    void seedDemo();

    // State changes, animated from where the cards were.
    void beginChange();
    void endChange(bool playerMove);
    bool tryMove(int from, int index, int to);
    bool tryDraw();
    bool tryUndo();
    void autoMove(int pile, int index);
    void afterChange(bool playerMove);
    void checkWin();

    void updateTouch(App& app, const Input& in);
    void updateKeys(App& app, const Input& in);
    void moveCursor(int dx, int dy);
    void clampCursor();

    // Layout
    void layout(const sol::State& s, float* xs, float* ys) const;
    bool hitCard(int x, int y, int& pile, int& index) const;
    int dropTarget(float cx, float cy) const;
    void pileRect(int pile, float& x, float& y, float& w, float& h) const;
    int selectedCard() const;

    void drawTable(Gfx& g);
    void drawToolbar(Gfx& g);
    void drawSparks(Gfx& g);

    static void aptHookFn(APT_HookType hook, void* param);
    aptHookCookie hook_;

    sol::Game game_;
    Stats stats_;
    double elapsed_ = 0;   // seconds played
    bool counted_ = false; // this game is in stats_.played
    bool wonThis_ = false;
    int finalScore_ = 0;
    bool dirty_ = false;
    float sinceSave_ = 0;
    int drawPref_ = 1;

    bool canAuto_ = false;
    bool autoRunning_ = false;
    float autoTimer_ = 0;

    // Animation: cards that moved slide from where they were.
    float posX_[sol::kCards], posY_[sol::kCards];     // where they are now
    float fromX_[sol::kCards], fromY_[sol::kCards];   // where they were
    bool moving_[sol::kCards] = {};
    float animT_ = 1;

    // Touch
    int pickPile_ = -1, pickIndex_ = -1;   // card under the stylus at touch-down
    bool dragging_ = false;
    float grabDX_ = 0, grabDY_ = 0;
    float dragX_ = 0, dragY_ = 0;          // top-left of the dragged card
    int dropPile_ = -1;                    // where it would land
    int lastCard_ = -1;                    // shown big on the top screen

    // Buttons
    bool cursorOn_ = false;
    int cursorPile_ = sol::kTab0, cursorIdx_ = 0;
    int heldPile_ = -1, heldIdx_ = -1;

    // Toolbar
    int pressed_ = -1;
    BackButton back_;

    // Win
    Spark sparks_[kSparks] = {};
    float winTime_ = 0, burst_ = 0;
    sol::Rng fx_{12345};
};
