// Host tests for Mines: the first dig is safe and opens an area, flood fill,
// chording, flags, winning and losing, the counts, saving, and a fuzz.
// Run: tools/test.sh
#include "games/MinesLogic.hpp"

#include <cstdio>
#include <cstdlib>
#include <string>

using namespace mines;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)
using R = Board::Result;

static int minesIn(const Board& b)
{
    int n = 0;
    for (int y = 0; y < b.height(); y++)
        for (int x = 0; x < b.width(); x++) n += b.mine(x, y);
    return n;
}

// Counts agree with the mines around, opened cells never hold a mine
// (unless lost), and revealedCount matches.
static void invariants(const Board& b)
{
    int open = 0, flags = 0;
    for (int y = 0; y < b.height(); y++)
        for (int x = 0; x < b.width(); x++) {
            int n = 0;
            for (int dy = -1; dy <= 1; dy++)
                for (int dx = -1; dx <= 1; dx++)
                    if ((dx || dy) && b.inside(x + dx, y + dy) && b.mine(x + dx, y + dy)) n++;
            if (b.laid()) CHECK(b.adjacent(x, y) == n);
            if (b.revealed(x, y)) { CHECK(!b.mine(x, y)); open++; }
            CHECK(!(b.revealed(x, y) && b.flagged(x, y)));
            flags += b.flagged(x, y);
        }
    CHECK(open == b.revealedCount());
    CHECK(flags == b.flags());
    if (b.laid()) CHECK(minesIn(b) == b.mineCount());
}

int main()
{
    CHECK(size(Beginner).w == 9 && size(Beginner).h == 9 && size(Beginner).mines == 10);
    CHECK(size(Intermediate).w == 16 && size(Intermediate).mines == 40);

    // The first dig is always safe and opens at least its 3x3 block.
    for (int id = 0; id < kSizes; id++)
        for (uint64_t seed = 1; seed <= 300; seed++) {
            Board b;
            b.reset(id, seed);
            CHECK(!b.laid() && b.sizeId() == id);
            const int x = (int)(seed * 7 % (uint64_t)b.width()), y = (int)(seed * 13 % (uint64_t)b.height());
            const R r = b.dig(x, y);
            CHECK(r == R::Opened || r == R::Won);
            CHECK(b.laid() && !b.lost() && b.revealed(x, y) && b.adjacent(x, y) == 0);
            CHECK(minesIn(b) == b.mineCount());
            for (int dy = -1; dy <= 1; dy++)
                for (int dx = -1; dx <= 1; dx++)
                    if (b.inside(x + dx, y + dy)) CHECK(!b.mine(x + dx, y + dy) && b.revealed(x + dx, y + dy));
            invariants(b);
        }
    // Too crowded for a clear block: still a safe first cell.
    {
        Board b;
        b.reset(3, 3, 8, 5);
        CHECK(b.dig(1, 1) == R::Won && b.won() && b.flags() == 8);
    }

    // A hand-made field (5x4), mines at (4,0) and (0,3):
    //   0 0 0 1 *
    //   0 0 0 1 1
    //   1 1 0 0 0
    //   * 1 0 0 0
    {
        Board b;
        b.reset(5, 4, 2, 1);
        b.layMinesAt({4, 15});
        CHECK(b.mineCount() == 2 && b.adjacent(3, 0) == 1 && b.adjacent(1, 3) == 1 && b.adjacent(2, 2) == 0);
        // Flood fill from a 0 opens everything but the two mines.
        CHECK(b.dig(2, 2) == R::Won);
        CHECK(b.won() && b.revealedCount() == 18 && b.flagged(4, 0) && b.flagged(0, 3) && b.minesLeft() == 0);
        invariants(b);
        CHECK(b.dig(0, 0) == R::Nothing);   // over
    }
    // Flood fill stops at numbers and leaves flagged cells alone.
    {
        Board b;
        b.reset(5, 4, 2, 1);
        b.layMinesAt({4, 15});
        CHECK(b.toggleFlag(0, 0));
        CHECK(b.dig(0, 0) == R::Nothing);           // flagged: no dig
        CHECK(b.dig(2, 0) == R::Opened);
        CHECK(!b.revealed(0, 0) && b.flagged(0, 0) && b.revealed(3, 0) && !b.revealed(4, 0) && b.revealed(1, 3));
        CHECK(!b.won());
        CHECK(b.toggleFlag(0, 0));                   // unflag, then dig it
        CHECK(b.dig(0, 0) == R::Won);
        invariants(b);
    }
    // Chording: a number with its flags placed opens the rest; with the
    // wrong flag it goes off; with too few flags nothing happens.
    {
        Board b;
        b.reset(4, 4, 2, 1);
        //   * 1 0 0      mines at (0,0) and (3,3)
        //   1 1 0 0
        //   0 0 1 1
        //   0 0 1 *
        b.layMinesAt({0, 15});
        CHECK(b.dig(1, 1) == R::Opened && b.revealedCount() == 1);   // a 1: no flood
        CHECK(b.chord(1, 1) == R::Nothing);                           // no flags yet
        CHECK(b.toggleFlag(0, 0));
        CHECK(b.chord(1, 1) == R::Won);   // the 0s it opens flood the rest
        CHECK(b.revealed(2, 2) && b.revealed(0, 1) && b.revealed(3, 0) && b.flagged(3, 3));
        CHECK(!b.toggleFlag(1, 1));          // over
        invariants(b);

        Board c;
        c.reset(4, 4, 2, 1);
        c.layMinesAt({0, 15});
        CHECK(c.dig(1, 1) == R::Opened);
        CHECK(c.toggleFlag(1, 0));            // wrong cell
        CHECK(c.chord(1, 1) == R::Boom);
        CHECK(c.lost() && c.explodedX() == 0 && c.explodedY() == 0);
        CHECK(c.dig(3, 0) == R::Nothing && !c.toggleFlag(3, 0));   // over
    }
    // Digging a revealed number chords (no flood: a field of 1s and 2s).
    {
        Board b;
        b.reset(3, 3, 2, 1);
        //   * 2 *
        //   1 2 1
        //   0 0 0
        b.layMinesAt({0, 2});
        CHECK(b.dig(1, 1) == R::Opened && b.revealedCount() == 1);
        CHECK(b.dig(1, 1) == R::Nothing);
        CHECK(b.toggleFlag(0, 0) && b.dig(1, 1) == R::Nothing);
        CHECK(b.toggleFlag(2, 0) && b.dig(1, 1) == R::Won);
        invariants(b);
    }
    // Digging a mine loses; the counter goes below zero with too many flags.
    {
        Board b;
        b.reset(4, 4, 2, 1);
        b.layMinesAt({0, 15});
        for (int x = 0; x < 4; x++) b.toggleFlag(x, 2);
        CHECK(b.minesLeft() == -2);
        CHECK(b.dig(3, 3) == R::Boom && b.lost() && !b.won() && b.explodedX() == 3);
    }

    // Save and load, mid-game and fresh.
    {
        Board b;
        b.reset(Intermediate, 77);
        b.dig(8, 8);
        b.toggleFlag(0, 0);
        b.seconds = 61.5;
        const std::string s = b.save();
        Board l;
        CHECK(l.load(s));
        CHECK(l.save() == s);
        CHECK(l.width() == 16 && l.sizeId() == Intermediate && l.flags() == 1 && l.revealedCount() == b.revealedCount());
        invariants(l);
        Board f;
        f.reset(Large, 3);
        Board g;
        CHECK(g.load(f.save()) && !g.laid() && g.width() == 24);
        // The game continues the same after loading.
        CHECK(g.dig(5, 5) == f.dig(5, 5));
        CHECK(g.save() == f.save());
        // Damaged saves are refused.
        CHECK(!l.load(""));
        CHECK(!l.load("mines 1 16 16 40\n"));
        std::string cut = s.substr(0, s.size() - 20);
        CHECK(!l.load(cut));
        std::string junk = s;
        junk[junk.find('\n') + 3] = 'x';
        CHECK(!l.load(junk));
        std::string extraMine = s;
        const size_t p = extraMine.find('.', extraMine.find('\n'));
        extraMine[p] = '*';
        CHECK(!l.load(extraMine));
        CHECK(l.save() == s);   // untouched by the failures
    }

    // Fuzz: random digs, flags and chords on every size keep the invariants,
    // and a game always ends won or lost if we keep digging.
    {
        uint64_t s = 12345;
        auto rnd = [&](int n) { s = s * 6364136223846793005ull + 1442695040888963407ull; return (int)((s >> 33) % (uint64_t)n); };
        int won = 0, lost = 0;
        for (int game = 0; game < 600; game++) {
            Board b;
            b.reset(game % kSizes, (uint64_t)game + 1);
            for (int k = 0; k < 4000 && !b.over(); k++) {
                const int x = rnd(b.width()), y = rnd(b.height());
                switch (rnd(4)) {
                case 0: b.toggleFlag(x, y); break;
                case 1: b.chord(x, y); break;
                default:
                    // Mostly play safe so games get far: unflag and dig.
                    if (b.laid() && b.mine(x, y) && rnd(8)) b.toggleFlag(x, y);
                    else b.dig(x, y);
                    break;
                }
                if (k % 200 == 0) invariants(b);
            }
            invariants(b);
            if (!b.over()) {   // finish: dig every safe cell
                for (int y = 0; y < b.height(); y++)
                    for (int x = 0; x < b.width(); x++)
                        if (!b.mine(x, y)) { if (b.flagged(x, y)) b.toggleFlag(x, y); b.dig(x, y); }
            }
            CHECK(b.over());
            won += b.won();
            lost += b.lost();
            if (b.won()) CHECK(b.revealedCount() == b.safeCells() && b.minesLeft() == 0);
            Board l;
            CHECK(l.load(b.save()) && l.save() == b.save());
        }
        CHECK(won > 0 && lost > 0);
    }

    // The Games hub's summary.
    {
        const double none[kSizes] = {0, 0, 0};
        const int zero[kSizes] = {0, 0, 0};
        games::Hub h = hubSummary(nullptr, none, zero, zero);
        CHECK(h.status == "Not played yet" && h.lines.empty());
        const double best[kSizes] = {42, 0, 0};
        const int won[kSizes] = {3, 0, 0}, played[kSizes] = {7, 2, 0};
        h = hubSummary(nullptr, best, won, played);
        CHECK(h.status == "Won 3 of 9");
        CHECK(h.lines.size() == 3 && h.lines[0] == "Won 3 of 9 games" && h.lines[1] == "Beginner: best 0:42, won 3 of 7" &&
              h.lines[2] == "Intermediate: won 0 of 2");
        Board b;
        b.reset(Intermediate, 5);
        b.dig(8, 8);
        b.seconds = 74;
        h = hubSummary(&b, best, won, played);
        CHECK(h.status == "Intermediate in progress" && h.lines.size() == 4 && h.lines[1] == "Game in progress: Intermediate, 1:14");
    }

    printf(fails ? "mines: %d FAILED\n" : "mines: all passed\n", fails);
    return fails != 0;
}
