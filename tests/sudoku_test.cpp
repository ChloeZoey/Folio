// Host tests for Sudoku: the solver, the generator (unique solutions at the
// asked difficulty, for many seeds), grading, the game (pencil marks, undo,
// hints, mistakes), saving, and reading handwritten digits. Run: tools/test.sh
#include "games/DigitInk.hpp"
#include "games/SudokuLogic.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace sudoku;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

// Every row, column and box holds 1..9 once.
static bool validSolution(const Grid& g)
{
    for (int i = 0; i < 81; i++) {
        if (g[i] < 1 || g[i] > 9) return false;
        for (uint8_t p : peers(i))
            if (g[p] == g[i]) return false;
    }
    return true;
}

int main()
{
    // A known puzzle with one solution (singles only).
    Grid easy;
    CHECK(fromString("530070000600195000098000060800060003400803001700020006060000280000419005000080079", easy));
    Grid sol{};
    CHECK(countSolutions(easy, 2, &sol) == 1);
    CHECK(validSolution(sol));
    CHECK(toString(sol) == "534678912672195348198342567859761423426853791713924856961537284287419635345286179");
    CHECK(grade(easy) == 1);
    // Breaking the rules: no solutions. Too few clues: more than one.
    Grid bad = easy;
    bad[2] = 5;
    CHECK(countSolutions(bad) == 0);
    Grid few{};
    few[0] = 1;
    CHECK(countSolutions(few, 2) == 2);
    CHECK(grade(sol) == 1);   // nothing to do is "easy"

    // Peers: 20 each, and symmetric.
    for (int i = 0; i < 81; i++) {
        int n = 0;
        for (uint8_t p : peers(i)) {
            n++;
            bool back = false;
            for (uint8_t q : peers(p)) back |= q == i;
            CHECK(back);
            CHECK(p != i);
        }
        CHECK(n == 20);
    }

    // The generator: many seeds per difficulty, each a unique-solution
    // puzzle whose givens agree with its solution, graded as asked.
    double worstMs[3] = {0, 0, 0}, totalMs[3] = {0, 0, 0};
    int clues[3] = {0, 0, 0};
    const int kSeeds = 120;
    for (int d = 0; d < kDifficulties; d++)
        for (int s = 1; s <= kSeeds; s++) {
            const auto t0 = std::chrono::steady_clock::now();
            const Puzzle p = generate(d, (uint64_t)s * 104729u + (uint64_t)d);
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            worstMs[d] = std::max(worstMs[d], ms);
            totalMs[d] += ms;
            clues[d] += p.clues;
            Grid only{};
            CHECK(countSolutions(p.givens, 2, &only) == 1);
            CHECK(only == p.solution);
            CHECK(validSolution(p.solution));
            int n = 0;
            for (int i = 0; i < 81; i++) {
                if (p.givens[i]) { n++; CHECK(p.givens[i] == p.solution[i]); }
                CHECK((p.givens[i] != 0) == (p.givens[80 - i] != 0));      // symmetric layout
            }
            CHECK(n == p.clues);
            CHECK(p.difficulty == d);
            CHECK(grade(p.givens) == p.level);
            CHECK(difficultyOf(p.level) == d);
            CHECK(p.level <= 3);   // never needs trial and error
            if (d == Easy) CHECK(p.clues >= 34);
        }
    // Harder means fewer clues on average.
    CHECK(clues[Easy] > clues[Medium]);
    // Same seed, same puzzle.
    CHECK(generate(Hard, 42).givens == generate(Hard, 42).givens);
    CHECK(generate(Hard, 42).givens != generate(Hard, 43).givens);
    for (int d = 0; d < 3; d++)
        printf("sudoku: %-6s avg %.2f ms, worst %.2f ms, %.1f clues (PC; the Old 3DS is roughly 50x slower)\n",
               difficultyName(d), totalMs[d] / kSeeds, worstMs[d], (double)clues[d] / kSeeds);

    // The game.
    Puzzle p;
    p.givens = easy;
    p.solution = sol;
    p.difficulty = Easy;
    Game g;
    g.start(p);
    CHECK(g.values == easy && !g.solved() && !g.canUndo());
    CHECK(g.place(0, 9) == Game::Move::None);   // a given
    const int e = 2;                             // an empty cell (solution 4)
    CHECK(sol[e] == 4 && !g.isGiven(e));
    // Pencil marks, and the digit placed nearby clears them.
    CHECK(g.toggleNote(e, 1) && g.toggleNote(e, 4) && g.notes[e] == ((1 << 1) | (1 << 4)));
    CHECK(g.toggleNote(3, 2) && g.toggleNote(3, 4));   // same row
    CHECK(g.toggleNote(62, 4));                         // unrelated
    CHECK(!g.toggleNote(0, 3));                         // a given takes none
    CHECK(g.place(e, 4) == Game::Move::Placed);
    CHECK(g.values[e] == 4 && g.notes[e] == 0);
    CHECK(g.notes[3] == (1 << 2));                       // 4 gone, 2 kept
    CHECK(g.notes[62] == (1 << 4));
    CHECK(!g.toggleNote(e, 5));                         // filled: no notes
    // Undo brings the marks back.
    CHECK(g.undo());
    CHECK(g.values[e] == 0 && g.notes[e] == ((1 << 1) | (1 << 4)) && g.notes[3] == ((1 << 2) | (1 << 4)));
    // A wrong digit counts a mistake and conflicts with its peers.
    CHECK(g.place(e, 5) == Game::Move::Wrong && g.mistakes == 1 && g.wrong(e));
    CHECK(g.conflict(e) && g.conflict(0));   // 5 is in the row already
    CHECK(g.place(e, 5) == Game::Move::Placed && g.values[e] == 0);   // the same digit again clears
    CHECK(g.place(e, 4) == Game::Move::Placed && !g.conflict(e));
    CHECK(g.erase(e) && g.values[e] == 0 && !g.erase(e));
    CHECK(!g.erase(0));
    // Hints: the selected cell, or a cell with one possibility.
    const int h1 = g.hint(e);
    CHECK(h1 == e && g.values[e] == 4 && g.hints == 1);
    const int h2 = g.hint(-1);
    CHECK(h2 >= 0 && g.values[h2] == sol[h2] && g.hints == 2);
    // Undo depth is capped.
    for (int k = 0; k < 400; k++) g.toggleNote(62, 1);
    CHECK(g.undoDepth() == Game::kUndoMax);
    // Finish it with hints: solved.
    Game h;
    h.start(p);
    int guard = 0;
    while (!h.solved() && guard++ < 100) CHECK(h.hint(-1) >= 0);
    CHECK(h.solved() && h.hints == h.filled() - 30);
    CHECK(h.hint(-1) == -1);
    // The last digit placed by hand reports Solved.
    CHECK(h.undo());
    int last = -1;
    for (int i = 0; i < 81; i++) if (!h.values[i]) last = i;
    CHECK(last >= 0 && h.place(last, sol[last]) == Game::Move::Solved);
    // count()
    CHECK(h.count(1) == 9);
    // restart()
    h.restart();
    CHECK(h.values == easy && h.hints == 0 && !h.canUndo());

    // Save and load.
    Game a;
    a.start(generate(Medium, 7));
    a.place(hintCell(a.values, a.solution), 1);
    a.toggleNote(hintCell(a.values, a.solution), 3);
    a.mistakes = 3;
    a.hints = 2;
    a.seconds = 123.4;
    a.autoNotes = false;
    const std::string text = a.save();
    Game b;
    CHECK(b.load(text));
    CHECK(b.givens == a.givens && b.solution == a.solution && b.values == a.values && b.notes == a.notes);
    CHECK(b.difficulty == Medium && b.mistakes == 3 && b.hints == 2 && std::fabs(b.seconds - 123.4) < 0.01 && !b.autoNotes);
    CHECK(b.save() == text);
    // Damaged saves are refused and leave the game as it was.
    Game c = b;
    CHECK(!c.load(""));
    CHECK(!c.load("sudoku 2\n"));
    std::string broken = text;
    broken[broken.find("\ns ") + 3] = broken[broken.find("\ns ") + 3] == '1' ? '2' : '1';   // a solution that breaks the rules
    CHECK(!c.load(broken));
    std::string short1 = text.substr(0, text.find("\nv "));
    CHECK(!c.load(short1));
    CHECK(c.values == b.values);
    // A given overwritten in the entries.
    std::string g2 = text;
    {
        const size_t gs = g2.find("\ng ") + 3, vs = g2.find("\nv ") + 3;
        for (int i = 0; i < 81; i++)
            if (g2[gs + i] != '0') { g2[vs + i] = g2[gs + i] == '9' ? '1' : (char)(g2[gs + i] + 1); break; }
    }
    CHECK(!c.load(g2));

    // Fuzz the game: random moves never break the invariants.
    {
        Rng r(99);
        Game f;
        f.start(generate(Hard, 5));
        for (int k = 0; k < 20000; k++) {
            const int i = r.below(81), d = 1 + r.below(9);
            switch (r.below(6)) {
            case 0: case 1: f.place(i, d); break;
            case 2: f.toggleNote(i, d); break;
            case 3: f.erase(i); break;
            case 4: f.undo(); break;
            case 5: if (r.below(20) == 0) f.hint(i); break;
            }
            if (k % 500 == 0) {
                for (int j = 0; j < 81; j++) {
                    CHECK(!f.isGiven(j) || f.values[j] == f.givens[j]);
                    CHECK(!(f.values[j] && f.notes[j]));
                    CHECK((f.notes[j] & ~0x3FE) == 0);
                }
                Game l;
                CHECK(l.load(f.save()) && l.values == f.values && l.notes == f.notes);
            }
        }
    }

    // Handwritten digits: the recognizer's own digit shapes, any size and
    // place on the screen, read back as digits.
    {
        hw::Recognizer rec;
        int read = 0, total = 0;
        for (const auto& shape : rec.builtinShapes()) {
            if (shape.ch.size() != 1 || shape.ch[0] < '1' || shape.ch[0] > '9') continue;
            for (int v = 0; v < 3; v++) {
                const float scale = 30.0f + 25.0f * v, ox = 40.0f + 60.0f * v, oy = 180.0f - 30.0f * v;
                std::vector<hw::Stroke> px;
                for (const hw::Stroke& s : shape.strokes) {
                    hw::Stroke t;
                    for (const hw::P& q : s) t.push_back({ox + q.x * scale, oy + q.y * scale});
                    px.push_back(t);
                }
                total++;
                const int d = digitink::read(rec, px);
                if (d == shape.ch[0] - '0') read++;
                else printf("digit %s read as %d (size %.0f)\n", shape.ch.c_str(), d, scale);
            }
        }
        CHECK(total >= 27);
        CHECK(read * 100 >= total * 95);
        CHECK(digitink::read(rec, {}) == 0);
        CHECK(digitink::digitFor("l") == 1 && digitink::digitFor("7") == 7 && digitink::digitFor("0") == 0 &&
              digitink::digitFor("x") == 0 && digitink::digitFor("12") == 0);
        printf("sudoku: %d/%d written digits read\n", read, total);
    }

    // The Games hub's summary.
    {
        const double none[kDifficulties] = {0, 0, 0};
        const int zero[kDifficulties] = {0, 0, 0};
        games::Hub h = hubSummary(nullptr, none, zero);
        CHECK(h.status == "Not played yet" && h.lines.empty());
        Game g;
        g.difficulty = Medium;
        for (int i = 0; i < 50; i++) g.values[i] = (uint8_t)(i % 9 + 1);
        g.seconds = 312;
        const double best[kDifficulties] = {251, 0, 0};
        const int solved[kDifficulties] = {3, 1, 0};
        h = hubSummary(&g, best, solved);
        CHECK(h.status == "Medium in progress \u00B7 50 of 81");
        CHECK(h.lines.size() == 4 && h.lines[0] == "Solved 4 puzzles" && h.lines[1] == "Puzzle in progress: Medium, 5:12" &&
              h.lines[2] == "Easy: best 4:11, 3 solved" && h.lines[3] == "Medium: 1 solved");
        h = hubSummary(nullptr, best, solved);
        CHECK(h.status == "Solved 4" && h.lines.size() == 3);
    }

    printf(fails ? "sudoku: %d FAILED\n" : "sudoku: all passed\n", fails);
    return fails != 0;
}
