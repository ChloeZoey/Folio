#pragma once
// Sudoku: puzzles made on the console (Easy, Medium, Hard; one solution
// each, see SudokuLogic.hpp), played on the touch screen.
//
// Bottom screen: the grid (tap a cell to select it), the numbers 1-9, and
// Pencil (pencil marks instead of digits), Erase, Undo, Hint and Write
// (write a digit with the stylus anywhere on the grid; it goes into the
// selected cell, read by Folio's handwriting recognizer). Top screen: time,
// difficulty, mistakes, best times, the selected cell's pencil marks and how
// many of each digit are left.
//
// Buttons: D-Pad / Circle Pad move, A opens a number picker (D-Pad, A to
// place), Y pencil, X erase, L undo, R hint, SELECT the menu (new puzzle,
// restart, options), B back. The game in progress is kept in
// games/sudoku.json with the best times and the number solved.

#include <3ds.h>
#include <vector>

#include "core/Scene.hpp"
#include "games/SudokuLogic.hpp"
#include "hw/Handwriting.hpp"
#include "ui/Widgets.hpp"

class SudokuScene : public Scene {
public:
    SudokuScene();
    ~SudokuScene() override;

    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return "Sudoku"; }

private:
    static void aptHookCb(APT_HookType hook, void* self);
    void load();
    void save();
    void dirty() { saveIn_ = 1.5f; }

    void newGame(App& app, int difficulty);
    void askNewGame(App& app, int difficulty);
    void openMenu(App& app);
    void input(int digit);
    void erase();
    void undo();
    void hint();
    void togglePencil();
    void toggleWrite();
    void readInk();
    void solvedNow();
    void flash(const char* msg, bool error = false);
    bool unfinished() const;   // a game with moves made, not solved

    void drawGrid(Gfx& g);
    void drawPad(Gfx& g);
    void drawPicker(Gfx& g);
    void drawSolved(Gfx& g);

    sudoku::Game game_;
    bool haveGame_ = false;
    bool solved_ = false;
    int nextDifficulty_ = sudoku::Easy;
    int sel_ = 40;
    bool pencil_ = false;
    bool write_ = false;
    bool showConflicts_ = true;
    bool showMistakes_ = true;
    double best_[sudoku::kDifficulties] = {};   // seconds, 0 = none (games solved without hints)
    int won_[sudoku::kDifficulties] = {};
    bool newBest_ = false;

    bool picker_ = false;
    int pick_ = 4;   // 0..8 in the picker

    // Write mode: ink in screen pixels.
    std::vector<hw::Stroke> ink_;
    bool inking_ = false;
    float inkIdle_ = 0;
    int read_ = 0;          // the digit last read (shown briefly)
    float readFlash_ = 0;

    const char* msg_ = nullptr;
    bool msgError_ = false;
    float msgTime_ = 0;

    int pressed_ = -1;
    float saveIn_ = -1;
    bool demo_ = false;     // debug sample game: never saved
    BackButton back_;
    aptHookCookie hook_;
};
