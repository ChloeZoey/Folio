#pragma once
// Sudoku: solver, generator, difficulty grading and the game state (pencil
// marks, undo, mistakes, saving). No 3DS dependencies: host-tested in
// tests/sudoku_test.cpp.
//
// Cells are numbered 0..80 row by row; a value of 0 is an empty cell. Pencil
// marks are a bit mask per cell, bit d (1..9) for digit d.
//
// Difficulty is graded by the hardest technique a person needs, found by a
// logical solver that tries the easiest technique first:
//   1  singles only (naked and hidden)                       -> Easy
//   2  + locked candidates, naked pairs/triples, hidden pairs -> Medium
//   3  + X-wing, swordfish, XY-wing                          -> Hard
// Puzzles that need trial and error (level 4) are never generated.

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "games/GameHub.hpp"

namespace sudoku {

using Grid = std::array<uint8_t, 81>;
using Notes = std::array<uint16_t, 81>;

enum Difficulty { Easy, Medium, Hard, kDifficulties };
const char* difficultyName(int d);

// Small deterministic generator (splitmix64), so a seed always makes the
// same puzzle on the PC and on the console.
struct Rng {
    uint64_t s;
    explicit Rng(uint64_t seed) : s(seed) {}
    uint32_t next();
    int below(int n);   // 0..n-1
};

// The 20 other cells sharing a row, column or box with cell i.
const std::array<uint8_t, 20>& peers(int i);
inline int rowOf(int i) { return i / 9; }
inline int colOf(int i) { return i % 9; }
inline int boxOf(int i) { return (i / 27) * 3 + (i % 9) / 3; }

// Number of solutions, counting up to `limit` (2 tells unique from not).
// The first solution found goes to *solution. 0 for a grid that breaks the
// rules already.
int countSolutions(const Grid& g, int limit = 2, Grid* solution = nullptr);

// Technique level (see above) a person needs to solve the puzzle: 1..3, or
// 4 when the logical solver gets stuck (trial and error). 0 if not solvable.
int grade(const Grid& puzzle);

// The difficulty a level is graded as (Hard covers 3 and 4).
int difficultyOf(int level);

struct Puzzle {
    Grid givens{};
    Grid solution{};
    int difficulty = Easy;
    int level = 1;
    int clues = 0;
    int attempts = 0;   // grids tried (for the tests and the timing tool)
};

// A puzzle with exactly one solution at the requested difficulty. Always
// returns one: after enough attempts it settles for the closest it made.
Puzzle generate(int difficulty, uint64_t seed);

// The cell a hint should fill next for the current values (wrong entries are
// ignored): an empty cell that has only one possible digit, or that is the
// only place for a digit in a row, column or box; failing that the empty cell
// with the fewest candidates. -1 when nothing is empty.
int hintCell(const Grid& values, const Grid& solution);

// Digits still possible in cell i given the values around it (bit d).
uint16_t candidates(const Grid& values, int i);

// A game in progress.
class Game {
public:
    Grid givens{}, solution{}, values{};
    Notes notes{};
    int difficulty = Easy;
    int mistakes = 0;
    int hints = 0;
    double seconds = 0;    // time played
    bool autoNotes = true; // placing a digit removes it from pencil marks around

    void start(const Puzzle& p);
    void restart();        // back to the givens; keeps the puzzle

    bool isGiven(int i) const { return givens[i] != 0; }
    bool empty(int i) const { return values[i] == 0; }
    bool wrong(int i) const { return values[i] && values[i] != solution[i]; }
    // The value also appears in the cell's row, column or box.
    bool conflict(int i) const;
    bool solved() const { return values == solution; }
    int count(int digit) const;   // cells holding this digit
    int filled() const;

    enum class Move { None, Placed, Wrong, Solved };
    // Puts digit d (1..9) in cell i. A digit equal to what is there already
    // clears it (tapping the same number again). Counts a mistake when it
    // isn't the solution's digit.
    Move place(int i, int d);
    bool toggleNote(int i, int d);   // false when the cell can't take notes
    bool erase(int i);               // value and notes; false if nothing to erase
    // Fills cell i (or the cell hintCell picks, if i is -1 or already right)
    // with its solution digit. Returns the cell filled, or -1.
    int hint(int i);
    bool undo();
    bool canUndo() const { return !undo_.empty(); }
    size_t undoDepth() const { return undo_.size(); }

    std::string save() const;
    bool load(const std::string& text);

    static constexpr size_t kUndoMax = 300;

private:
    struct Snap { Grid values; Notes notes; };
    std::vector<Snap> undo_;
    void push();
};

// Puzzle as 81 digits ('0' for empty) and back.
std::string toString(const Grid& g);
bool fromString(const std::string& s, Grid& g);

// The Games hub's summary: `playing` is the puzzle in progress (null if none
// or solved), `best` the best times in seconds (0 = none) and `solved` the
// puzzles solved, per difficulty.
games::Hub hubSummary(const Game* playing, const double best[kDifficulties], const int solved[kDifficulties]);

} // namespace sudoku
