#include "games/MinesLogic.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace mines {

namespace {
const Size kSizeTable[kSizes] = {
    {"Beginner", 9, 9, 10},
    {"Intermediate", 16, 16, 40},
    {"Large", 24, 16, 72},
};

uint32_t nextRand(uint64_t& s)
{
    uint64_t z = (s += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return (uint32_t)((z ^ (z >> 31)) >> 32);
}

constexpr int kMaxSide = 64;
} // namespace

const Size& size(int id) { return kSizeTable[std::clamp(id, 0, kSizes - 1)]; }

void Board::reset(int w, int h, int mines, uint64_t seed)
{
    w_ = std::clamp(w, 2, kMaxSide);
    h_ = std::clamp(h, 2, kMaxSide);
    mines_ = std::clamp(mines, 1, w_ * h_ - 1);
    sizeId_ = -1;
    for (int i = 0; i < kSizes; i++)
        if (kSizeTable[i].w == w_ && kSizeTable[i].h == h_ && kSizeTable[i].mines == mines_) sizeId_ = i;
    seed_ = seed;
    cells_.assign((size_t)(w_ * h_), 0);
    laid_ = lost_ = won_ = false;
    boomX_ = boomY_ = -1;
    flags_ = open_ = 0;
    seconds = 0;
}

void Board::reset(int sizeId, uint64_t seed)
{
    const Size& s = size(sizeId);
    reset(s.w, s.h, s.mines, seed);
}

int Board::flagsAround(int x, int y) const
{
    int n = 0;
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++)
            if ((dx || dy) && inside(x + dx, y + dy) && flagged(x + dx, y + dy)) n++;
    return n;
}

void Board::count()
{
    for (int y = 0; y < h_; y++)
        for (int x = 0; x < w_; x++) {
            int n = 0;
            for (int dy = -1; dy <= 1; dy++)
                for (int dx = -1; dx <= 1; dx++)
                    if ((dx || dy) && inside(x + dx, y + dy) && mine(x + dx, y + dy)) n++;
            at(x, y) = (uint8_t)((at(x, y) & 0x0F) | (n << 4));
        }
}

void Board::lay(int safeX, int safeY)
{
    // Keep the 3x3 block around the first dig clear when there is room for
    // the mines elsewhere; otherwise just the cell itself.
    const bool roomy = w_ * h_ - 9 >= mines_;
    std::vector<int> spots;
    spots.reserve(cells_.size());
    for (int y = 0; y < h_; y++)
        for (int x = 0; x < w_; x++) {
            const bool near = std::abs(x - safeX) <= 1 && std::abs(y - safeY) <= 1;
            if (roomy ? near : (x == safeX && y == safeY)) continue;
            spots.push_back(y * w_ + x);
        }
    uint64_t s = seed_;
    for (int k = 0; k < mines_; k++) {   // partial Fisher-Yates
        const int j = k + (int)(nextRand(s) % (uint32_t)(spots.size() - (size_t)k));
        std::swap(spots[(size_t)k], spots[(size_t)j]);
        cells_[(size_t)spots[(size_t)k]] |= kMine;
    }
    laid_ = true;
    count();
}

void Board::layMinesAt(const std::vector<int>& cellsWithMines)
{
    for (uint8_t& c : cells_) c &= (uint8_t)~kMine;
    for (int i : cellsWithMines)
        if (i >= 0 && i < (int)cells_.size()) cells_[(size_t)i] |= kMine;
    mines_ = 0;
    for (uint8_t c : cells_) mines_ += c & kMine;
    laid_ = true;
    count();
}

void Board::finishWin()
{
    won_ = true;
    flags_ = 0;
    for (uint8_t& c : cells_) {
        if (c & kMine) c |= kFlag;
        else c &= (uint8_t)~kFlag;
        flags_ += (c & kFlag) ? 1 : 0;
    }
}

Board::Result Board::open(int x, int y)
{
    // Iterative flood fill: open the cell, and around every 0 open the rest.
    std::vector<int> stack;
    stack.push_back(y * w_ + x);
    bool any = false;
    while (!stack.empty()) {
        const int i = stack.back();
        stack.pop_back();
        uint8_t& c = cells_[(size_t)i];
        if (c & (kOpen | kFlag | kMine)) continue;
        c |= kOpen;
        open_++;
        any = true;
        if ((c >> 4) != 0) continue;
        const int cx = i % w_, cy = i / w_;
        for (int dy = -1; dy <= 1; dy++)
            for (int dx = -1; dx <= 1; dx++) {
                const int nx = cx + dx, ny = cy + dy;
                if ((dx || dy) && inside(nx, ny) && !(cell(nx, ny) & (kOpen | kFlag))) stack.push_back(ny * w_ + nx);
            }
    }
    if (open_ >= safeCells()) { finishWin(); return Result::Won; }
    return any ? Result::Opened : Result::Nothing;
}

Board::Result Board::dig(int x, int y)
{
    if (over() || !inside(x, y)) return Result::Nothing;
    if (revealed(x, y)) return chord(x, y);
    if (flagged(x, y)) return Result::Nothing;
    if (!laid_) lay(x, y);
    if (mine(x, y)) {
        lost_ = true;
        boomX_ = x;
        boomY_ = y;
        return Result::Boom;
    }
    return open(x, y);
}

Board::Result Board::chord(int x, int y)
{
    if (over() || !inside(x, y) || !revealed(x, y)) return Result::Nothing;
    const int n = adjacent(x, y);
    if (n == 0 || flagsAround(x, y) != n) return Result::Nothing;
    Result out = Result::Nothing;
    // Any unflagged mine around goes off; the rest open.
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++) {
            const int nx = x + dx, ny = y + dy;
            if (!(dx || dy) || !inside(nx, ny) || revealed(nx, ny) || flagged(nx, ny)) continue;
            if (mine(nx, ny)) {
                if (!lost_) { boomX_ = nx; boomY_ = ny; }
                lost_ = true;
                out = Result::Boom;
            }
        }
    if (lost_) return Result::Boom;
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++) {
            const int nx = x + dx, ny = y + dy;
            if (!(dx || dy) || !inside(nx, ny) || revealed(nx, ny) || flagged(nx, ny)) continue;
            const Result r = open(nx, ny);
            if (r == Result::Won) return r;
            if (r == Result::Opened) out = r;
        }
    return out;
}

bool Board::toggleFlag(int x, int y)
{
    if (over() || !inside(x, y) || revealed(x, y)) return false;
    at(x, y) ^= kFlag;
    flags_ += flagged(x, y) ? 1 : -1;
    return true;
}

// One line of header, then one character per cell:
//   '.' hidden   'f' flagged   'o' open; with a mine underneath '*', 'F', 'O'
std::string Board::save() const
{
    char head[160];
    snprintf(head, sizeof head, "mines 1 %d %d %d %d %d %d %d %d %d %.1f %llu\n", w_, h_, mines_, sizeId_, laid_ ? 1 : 0,
             lost_ ? 1 : 0, won_ ? 1 : 0, boomX_, boomY_, seconds, (unsigned long long)seed_);
    std::string out = head;
    out.reserve(out.size() + cells_.size() + (size_t)h_);
    for (int y = 0; y < h_; y++) {
        for (int x = 0; x < w_; x++) {
            const uint8_t c = cell(x, y);
            const bool m = c & kMine;
            out += (c & kOpen) ? (m ? 'O' : 'o') : (c & kFlag) ? (m ? 'F' : 'f') : (m ? '*' : '.');
        }
        out += '\n';
    }
    return out;
}

bool Board::load(const std::string& text)
{
    int w, h, m, sid, laid, lost, won, bx, by;
    double secs;
    unsigned long long seed;
    int used = 0;
    if (sscanf(text.c_str(), "mines 1 %d %d %d %d %d %d %d %d %d %lf %llu\n%n", &w, &h, &m, &sid, &laid, &lost, &won, &bx,
               &by, &secs, &seed, &used) != 11 || used <= 0)
        return false;
    if (w < 2 || h < 2 || w > kMaxSide || h > kMaxSide || m < 1 || m >= w * h) return false;
    Board b;
    b.reset(w, h, m, seed);
    b.sizeId_ = sid >= 0 && sid < kSizes ? sid : -1;
    b.laid_ = laid != 0;
    b.lost_ = lost != 0;
    b.won_ = won != 0;
    b.boomX_ = bx;
    b.boomY_ = by;
    b.seconds = secs < 0 ? 0 : secs;
    size_t at = (size_t)used;
    int mineCells = 0;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++, at++) {
            if (at >= text.size()) return false;
            uint8_t c = 0;
            switch (text[at]) {
            case '.': break;
            case 'f': c = kFlag; break;
            case 'o': c = kOpen; break;
            case '*': c = kMine; break;
            case 'F': c = kMine | kFlag; break;
            case 'O': c = kMine | kOpen; break;
            default: return false;
            }
            b.at(x, y) = c;
            mineCells += c & kMine;
            if (c & kFlag) b.flags_++;
            if ((c & kOpen) && !(c & kMine)) b.open_++;
        }
        if (at >= text.size() || text[at] != '\n') return false;
        at++;
    }
    if (b.laid_ && mineCells != m) return false;
    if (!b.laid_ && (mineCells != 0 || b.open_ != 0)) return false;
    if (b.laid_) b.count();
    *this = b;
    return true;
}

games::Hub hubSummary(const Board* playing, const double best[kSizes], const int won[kSizes], const int played[kSizes])
{
    games::Hub h;
    int w = 0, p = 0;
    for (int s = 0; s < kSizes; s++) { w += won[s]; p += played[s]; }
    const char* name = playing && playing->sizeId() >= 0 ? size(playing->sizeId()).name : "Custom";
    if (playing) h.status = std::string(name) + " in progress";
    else if (p) h.status = "Won " + games::hubNumber(w) + " of " + games::hubNumber(p);
    else h.status = "Not played yet";
    if (p) h.lines.push_back("Won " + games::hubNumber(w) + " of " + games::hubCount(p, "game", "games"));
    if (playing) h.lines.push_back(std::string("Game in progress: ") + name + ", " + games::hubClock(playing->seconds));
    for (int s = 0; s < kSizes && (int)h.lines.size() < games::kHubLines; s++) {
        if (!played[s]) continue;
        std::string line = std::string(size(s).name) + ": ";
        if (best[s] > 0) line += "best " + games::hubClock(best[s]) + ", ";
        h.lines.push_back(line + "won " + games::hubNumber(won[s]) + " of " + games::hubNumber(played[s]));
    }
    return h;
}

} // namespace mines
