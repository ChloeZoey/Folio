#pragma once
// Mines: a minefield on a grid. Dig a cell to see how many of its eight
// neighbours hide a mine; flag the ones you think are mines; dig every safe
// cell to win. No 3DS dependencies: host-tested in tests/mines_test.cpp.
//
// The mines are laid on the first dig, away from it: the first dig is always
// safe and (when the field has room) opens an area, as the 3x3 block around
// it is kept clear.

#include <cstdint>
#include <string>
#include <vector>

#include "games/GameHub.hpp"

namespace mines {

struct Size {
    const char* name;
    int w, h, mines;
};
enum SizeId { Beginner, Intermediate, Large, kSizes };
const Size& size(int id);

class Board {
public:
    enum class Result { Nothing, Opened, Boom, Won };

    // A fresh field (mines are laid on the first dig, from `seed`).
    void reset(int w, int h, int mines, uint64_t seed);
    void reset(int sizeId, uint64_t seed);

    int width() const { return w_; }
    int height() const { return h_; }
    int mineCount() const { return mines_; }
    int sizeId() const { return sizeId_; }   // -1 for a custom size
    bool inside(int x, int y) const { return x >= 0 && y >= 0 && x < w_ && y < h_; }

    bool mine(int x, int y) const { return cell(x, y) & kMine; }
    bool revealed(int x, int y) const { return cell(x, y) & kOpen; }
    bool flagged(int x, int y) const { return cell(x, y) & kFlag; }
    int adjacent(int x, int y) const { return cell(x, y) >> 4; }   // mines around (valid once laid)
    int flagsAround(int x, int y) const;

    bool laid() const { return laid_; }       // first dig done
    bool over() const { return lost_ || won_; }
    bool won() const { return won_; }
    bool lost() const { return lost_; }
    int explodedX() const { return boomX_; }   // the mine dug, once lost
    int explodedY() const { return boomY_; }
    int flags() const { return flags_; }
    int minesLeft() const { return mines_ - flags_; }   // what the counter shows (may go below 0)
    int revealedCount() const { return open_; }
    int safeCells() const { return w_ * h_ - mines_; }

    // Dig a hidden, unflagged cell. Digging a revealed number chords.
    Result dig(int x, int y);
    // On a revealed number whose flags around match it: dig every other
    // hidden neighbour. Nothing otherwise.
    Result chord(int x, int y);
    // Flag or unflag a hidden cell; false if it can't be flagged.
    bool toggleFlag(int x, int y);

    // For tests: lay the mines at these cells instead of at random (before
    // the first dig).
    void layMinesAt(const std::vector<int>& cells);

    double seconds = 0;   // time played (kept by the scene, saved here)

    std::string save() const;
    bool load(const std::string& text);

private:
    static constexpr uint8_t kMine = 1, kOpen = 2, kFlag = 4;
    uint8_t cell(int x, int y) const { return cells_[(size_t)(y * w_ + x)]; }
    uint8_t& at(int x, int y) { return cells_[(size_t)(y * w_ + x)]; }
    void lay(int safeX, int safeY);
    void count();
    Result open(int x, int y);   // flood fill from a safe cell
    void finishWin();

    int w_ = 9, h_ = 9, mines_ = 10, sizeId_ = Beginner;
    uint64_t seed_ = 1;
    std::vector<uint8_t> cells_;   // bit 0 mine, 1 open, 2 flag; high nibble: mines around
    bool laid_ = false, lost_ = false, won_ = false;
    int boomX_ = -1, boomY_ = -1;
    int flags_ = 0, open_ = 0;
};

// The Games hub's summary: `playing` is the field in progress (null if none),
// and per size the best times in seconds (0 = none), games won and played.
games::Hub hubSummary(const Board* playing, const double best[kSizes], const int won[kSizes], const int played[kSizes]);

} // namespace mines
