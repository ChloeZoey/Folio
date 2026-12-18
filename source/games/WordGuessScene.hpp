#pragma once
// Word guess: find the hidden five-letter word in six tries.
//
// Top screen: the board (six rows of five tiles). After each guess the tiles
// show what is known: right place (filled, with a bar under the letter), in
// the word elsewhere (filled, with a corner notch) or not in the word (grey).
// The marks make the colours unnecessary to read; a high-contrast palette
// (orange / blue) is in the … menu. SELECT or Stats shows the statistics
// (played, win %, streaks, guess distribution) in place of the board.
//
// Bottom screen: Daily | Practice, Write, Stats, …, a panel with the game's
// state, and a keyboard whose keys take the marks of the letters guessed.
// Write swaps the keyboard for a pad: write letters (one at a time or the
// whole word) and they are read with Folio's handwriting recognizer.
//
// Daily: the same word for everyone on a date, one a day, with a countdown to
// the next. Practice: a new random word whenever you like.
//
// Buttons: D-Pad / Circle Pad move on the keyboard, A presses the key,
// Y deletes, X or START enters the guess, L / R switch Daily / Practice,
// SELECT statistics, B leaves (everything is saved). Games in progress, the
// stats and the options are kept in sdmc:/3ds/Folio/games/wordguess.json.
// Rules and word lists: games/WordGuessLogic.

#include <3ds.h>
#include <string>
#include <vector>

#include "core/Scene.hpp"
#include "games/WordGuessLogic.hpp"
#include "hw/Handwriting.hpp"
#include "ui/Widgets.hpp"

class WordGuessScene : public Scene {
public:
    WordGuessScene();
    ~WordGuessScene() override;

    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return "Word guess"; }
    bool handlesStart() const override { return true; }   // START enters the guess
    void onResume(App& app) override;

private:
    wordguess::Game& game() { return save_.mode == 0 ? save_.daily : save_.practice; }
    const wordguess::Game& game() const { return save_.mode == 0 ? save_.daily : save_.practice; }
    wordguess::Stats& stats() { return save_.mode == 0 ? save_.dailyStats : save_.practiceStats; }
    const wordguess::Stats& stats() const { return save_.mode == 0 ? save_.dailyStats : save_.practiceStats; }

    void load();
    void save();
    void refreshDay(bool opening = false);   // today's daily word (new day: a new game)
    void newPractice();
    void setMode(int mode);
    void typeLetter(char c);
    void eraseLetter();
    void enter(App& app);
    void finished(App& app);      // a game just ended
    void pressKey(App& app, int key);
    void openMenu(App& app);
    void seedDebug();

    // Handwriting
    void readInk(App& app);
    void debugInk(const char* text);

    void drawBoard(Gfx& g);
    void drawStats(Gfx& g);
    void drawSide(Gfx& g);
    void drawTile(Gfx& g, float x, float y, float w, float h, char letter, wordguess::Mark m, int state);
    void drawKeyboard(Gfx& g);
    void drawPad(Gfx& g);
    void drawPanelInfo(Gfx& g);

    static void aptHookCb(APT_HookType hook, void* self);
    aptHookCookie hook_;

    wordguess::Save save_;
    bool dirty_ = false;
    bool noSave_ = false;          // debug screenshots: never written
    int today_ = 0;
    float clockCheck_ = 0;

    // Animation
    float time_ = 0;
    int revealRow_ = -1;           // row whose tiles are turning over
    float revealT_ = 0;
    float shakeT_ = 0;             // > 0: the typed row shakes (not a word)
    float statsIn_ = -1;           // >= 0: counting down to showing the stats
    bool showStats_ = false;
    int justWon_ = 0;              // guesses of the game just won (its bar is highlighted), 0 none
    std::string message_;          // panel message ("Not in the word list")
    float messageT_ = 0;

    // Keyboard
    int focus_ = -1;               // key index with the D-pad highlight, -1 hidden
    int held_ = -1;                // key or button under the stylus
    wordguess::Mark keyMarks_[26] = {};

    // Handwriting pad
    std::vector<std::vector<hw::P>> ink_;
    bool drawing_ = false;
    float idle_ = 0;
    bool readNext_ = false;

    BackButton back_;
};
