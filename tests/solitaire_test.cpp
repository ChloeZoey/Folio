// Host-side unit tests for Klondike (games/SolitaireLogic): dealing, legal
// moves, draw-3 recycling, undo, the save format, auto-finish, and a random
// play fuzz that must never reach an illegal state.
// Run: tools/test.sh
#include "games/SolitaireLogic.hpp"

#include <cstdio>
#include <cstring>

using namespace sol;
int fails = 0;
#define CHECK(cond)                                                    \
    do {                                                               \
        if (!(cond)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #cond); } \
    } while (0)

int card(int suit, int rank) { return suit * 13 + rank; }
enum { S = 0, H = 1, D = 2, C = 3 };

int countCards(const State& s)
{
    int n = 0;
    for (int i = 0; i < kPiles; i++) n += s.p[i].n;
    return n;
}

// An empty table with every card on the stock (for building positions).
State emptyTable(int draw = 1)
{
    State s;
    s.draw = (uint8_t)draw;
    for (int c = 0; c < kCards; c++) s.p[kStock].c[s.p[kStock].n++] = (uint8_t)c;
    return s;
}

// Takes `c` out of wherever it is (positions built by hand).
void take(State& s, int c)
{
    for (int i = 0; i < kPiles; i++) {
        Pile& p = s.p[i];
        for (int k = 0; k < p.n; k++)
            if (p.c[k] == c) {
                memmove(p.c + k, p.c + k + 1, p.n - k - 1);
                p.n--;
                p.c[p.n] = 0;
                if (p.down > p.n) p.down = p.n;
                return;
            }
    }
}
void put(State& s, int pile, int c) { take(s, c); s.p[pile].c[s.p[pile].n++] = (uint8_t)c; }

void testDeal()
{
    const State s = deal(12345, 1);
    CHECK(valid(s));
    CHECK(countCards(s) == 52);
    for (int col = 0; col < 7; col++) {
        CHECK(s.p[kTab0 + col].n == col + 1);
        CHECK(s.p[kTab0 + col].down == col);
    }
    CHECK(s.p[kStock].n == 24);
    CHECK(s.p[kWaste].n == 0);
    CHECK(deal(12345, 1) == s);               // same seed, same deal
    CHECK(deal(54321, 1) != s);
    CHECK(deal(12345, 3).draw == 3);
}

void testMoves()
{
    State s = emptyTable();
    put(s, kTab0, card(S, 7));       // black 8
    put(s, kTab0 + 1, card(H, 6));   // red 7
    put(s, kTab0 + 2, card(S, 6));   // black 7
    put(s, kTab0 + 3, card(H, 12));  // red king
    CHECK(canMove(s, kTab0 + 1, 0, kTab0));     // red 7 on black 8
    CHECK(!canMove(s, kTab0 + 2, 0, kTab0));    // black 7 on black 8
    CHECK(!canMove(s, kTab0, 0, kTab0 + 1));    // 8 on a 7
    CHECK(canMove(s, kTab0 + 3, 0, kTab0 + 4)); // king to an empty column
    CHECK(!canMove(s, kTab0 + 1, 0, kTab0 + 4));// a 7 can't
    CHECK(!canMove(s, kTab0 + 1, 0, kStock));
    CHECK(!canMove(s, kTab0 + 1, 0, kWaste));

    // Foundations: aces first, then up by suit.
    put(s, kTab0 + 5, card(D, 0));
    CHECK(canMove(s, kTab0 + 5, 0, kFound0));
    CHECK(move(s, kTab0 + 5, 0, kFound0));
    CHECK(s.score == kToFoundation);
    put(s, kTab0 + 5, card(D, 1));
    put(s, kTab0 + 6, card(H, 1));
    CHECK(canMove(s, kTab0 + 5, 0, kFound0));
    CHECK(!canMove(s, kTab0 + 6, 0, kFound0));   // wrong suit
    CHECK(!canMove(s, kTab0 + 5, 0, kFound0 + 1));   // a 2 on an empty foundation
    CHECK(foundationFor(s, card(D, 1)) == kFound0);
    CHECK(foundationFor(s, card(C, 0)) == kFound0 + 1);
    CHECK(foundationFor(s, card(C, 1)) == -1);

    // Runs: red 7 on black 8 moves as one; only the top card goes up.
    CHECK(move(s, kTab0 + 1, 0, kTab0));
    CHECK(s.p[kTab0].n == 2);
    CHECK(isRun(s, kTab0, 0));
    put(s, kTab0 + 1, card(C, 8));   // black 9: the 8-7 run moves onto... no, needs red 9
    CHECK(!canMove(s, kTab0, 0, kTab0 + 1));
    put(s, kTab0 + 2, card(D, 8));   // red 9
    CHECK(canMove(s, kTab0, 0, kTab0 + 2));
    CHECK(!canMove(s, kTab0, 0, kFound0));   // a run can't go to a foundation
    CHECK(bestTarget(s, kTab0, 0) == kTab0 + 2);
}

void testFlipAndScore()
{
    State s = emptyTable();
    put(s, kTab0, card(C, 3));
    put(s, kTab0, card(H, 0));
    s.p[kTab0].down = 1;
    CHECK(move(s, kTab0, 1, kFound0));
    CHECK(s.p[kTab0].down == 0);       // the 4 of clubs turned over
    CHECK(s.score == kToFoundation + kFlip);
    // From the foundation back down costs points.
    put(s, kTab0 + 1, card(S, 1));     // black 2 for the red ace
    CHECK(move(s, kFound0, 0, kTab0 + 1));
    CHECK(s.score == kToFoundation + kFlip + kFoundToTab);
}

void testDrawAndRecycle()
{
    State s = deal(7, 3);
    const int stock = s.p[kStock].n;   // 24
    int draws = 0;
    while (s.p[kStock].n > 0) { CHECK(draw(s)); draws++; }
    CHECK(draws == 8);
    CHECK(s.p[kWaste].n == stock);
    // The waste's top is the last card turned; recycling gives the original order back.
    State before = deal(7, 3);
    CHECK(draw(s));   // recycle
    CHECK(s.passes == 1);
    CHECK(s.p[kWaste].n == 0);
    CHECK(memcmp(s.p[kStock].c, before.p[kStock].c, (size_t)stock) == 0);
    CHECK(s.score == 0);   // never below zero

    // Draw 3 with 2 left turns 2.
    State t = emptyTable(3);
    t.p[kStock].n = 2;   // pretend: only the first two remain on the stock (not a valid table)
    CHECK(draw(t));
    CHECK(t.p[kWaste].n == 2 && t.p[kStock].n == 0);
    State e = emptyTable();
    e.p[kStock].n = 0;
    CHECK(!draw(e));   // nothing to turn
    // Recycling costs 100 points in draw 1, 20 in draw 3.
    State u = deal(9, 1);
    u.score = 150;
    while (u.p[kStock].n) draw(u);
    draw(u);
    CHECK(u.score == 50);
    State v = deal(9, 3);
    v.score = 150;
    while (v.p[kStock].n) draw(v);
    draw(v);
    CHECK(v.score == 130);
}

void testUndo()
{
    Game g;
    g.newGame(99, 1);
    const State start = g.state();
    std::vector<State> seen{start};
    Rng rng(5);
    for (int i = 0; i < 60; i++) {
        // Any legal move, else a draw.
        bool done = false;
        for (int from = kWaste; from < kPiles && !done; from++)
            for (int idx = 0; idx < g.state().p[from].n && !done; idx++) {
                const int t = bestTarget(g.state(), from, idx);
                if (t >= 0 && rng.below(3) == 0) done = g.move(from, idx, t);
            }
        if (!done && !g.draw()) break;
        seen.push_back(g.state());
    }
    for (int i = (int)seen.size() - 1; i > 0; i--) {
        CHECK(g.state() == seen[i]);
        CHECK(g.undo());
    }
    CHECK(g.state() == start);
    CHECK(!g.undo());

    // The history is capped: after 250 draws, 200 undos are possible.
    g.newGame(3, 1);
    for (int i = 0; i < 250; i++) g.draw();
    CHECK(g.undoCount() == kUndoMax);
    int n = 0;
    while (g.undo()) n++;
    CHECK(n == kUndoMax);
    CHECK(g.state().moves == 50);
}

void testSaveLoad()
{
    Game g;
    g.newGame(4242, 3);
    for (int i = 0; i < 30; i++) {
        bool moved = false;
        for (int from = kWaste; from < kPiles && !moved; from++)
            for (int idx = 0; idx < g.state().p[from].n && !moved; idx++) {
                const int t = bestTarget(g.state(), from, idx);
                if (t >= 0 && !(isTableau(from) && isTableau(t) && idx == g.state().p[from].down)) moved = g.move(from, idx, t);
            }
        if (!moved) g.draw();
    }
    const std::string text = g.save();
    Game h;
    CHECK(h.load(text));
    CHECK(h.state() == g.state());
    CHECK(h.seed() == 4242);
    CHECK(h.undoCount() == g.undoCount());
    CHECK(h.save() == text);
    while (g.undo()) {
        CHECK(h.undo());
        CHECK(h.state() == g.state());
    }
    CHECK(!h.undo());

    State s;
    CHECK(decode(encode(g.state()), s) && s == g.state());
    // Damaged saves are refused, not half loaded.
    CHECK(!h.load(""));
    CHECK(!h.load("solitaire 1\n5\nnonsense\n"));
    std::string bad = encode(g.state());
    for (char& ch : bad)
        if (ch == 'B') { ch = 'C'; break; }   // a card twice, another missing
    CHECK(!decode(bad, s));
    CHECK(!decode(encode(g.state()) + "A", s));
    CHECK(!decode("1,0,0,0", s));
}

// A position one step from the end: auto-finish plays it out.
void testAutoFinish()
{
    State s = deal(1, 1);
    CHECK(!canAutoFinish(s));   // face-down cards
    // Build: all cards in the foundations except the four kings and queens,
    // queens on kings in the columns, alternating so they're runs.
    State t = emptyTable();
    for (int suit = 0; suit < 4; suit++)
        for (int r = 0; r < 11; r++) put(t, kFound0 + suit, card(suit, r));
    put(t, kTab0, card(S, 12));
    put(t, kTab0, card(H, 11));
    put(t, kTab0 + 1, card(H, 12));
    put(t, kTab0 + 1, card(S, 11));
    put(t, kTab0 + 2, card(D, 12));
    put(t, kTab0 + 3, card(C, 12));
    put(t, kWaste, card(C, 11));
    put(t, kStock, card(D, 11));
    CHECK(valid(t));
    CHECK(canAutoFinish(t));
    int steps = 0;
    while (!won(t) && steps < 100) { CHECK(autoStep(t)); steps++; CHECK(valid(t)); }
    CHECK(won(t));
    CHECK(!autoStep(t));
    CHECK(!canAutoFinish(t));

    // Not while a column still hides a card.
    State u = emptyTable();
    for (int suit = 0; suit < 4; suit++)
        for (int r = 0; r < 12; r++) put(u, kFound0 + suit, card(suit, r));
    put(u, kTab0, card(S, 12));
    put(u, kTab0, card(H, 12));
    u.p[kTab0].down = 1;
    put(u, kTab0 + 1, card(D, 12));
    put(u, kTab0 + 2, card(C, 12));
    CHECK(valid(u));
    CHECK(!canAutoFinish(u));
}

int timeBonusChecks()
{
    CHECK(timeBonus(10) == 0);
    CHECK(timeBonus(100) == 7000);
    return 0;
}

// One step of a simple greedy player: up to the foundations first, then a
// move that turns a card over, then the waste onto the table. False if none.
bool greedyStep(Game& g)
{
    for (int from = kWaste; from < kPiles; from++) {
        const Pile& p = g.state().p[from];
        if (!p.n || isFoundation(from)) continue;
        const int f = foundationFor(g.state(), p.top());
        if (f >= 0) return g.move(from, p.n - 1, f);
    }
    for (int from = kTab0; from < kPiles; from++) {
        const Pile& p = g.state().p[from];
        if (!p.n || p.down == 0) continue;
        const int t = bestTarget(g.state(), from, p.down);
        if (t >= 0 && isTableau(t)) return g.move(from, p.down, t);
    }
    if (g.state().p[kWaste].n) {
        const int t = bestTarget(g.state(), kWaste, g.state().p[kWaste].n - 1);
        if (t >= 0) return g.move(kWaste, g.state().p[kWaste].n - 1, t);
    }
    return false;
}

// Random legal play from many deals: every state is valid, 52 cards always,
// undo always lands on the exact state before, and auto-finish (when it says
// it can) always wins.
void testFuzz()
{
    int wins = 0, autos = 0;
    for (uint32_t seed = 1; seed <= 300; seed++) {
        Game g;
        g.newGame(seed * 2654435761u, seed % 2 ? 1 : 3);
        Rng rng(seed);
        for (int step = 0; step < 1500; step++) {
            const State before = g.state();
            int from = rng.below(kPiles);
            const Pile& p = g.state().p[from];
            bool acted = false;
            const int r = rng.below(10);
            if (r < 4 && seed % 3) {
                acted = greedyStep(g) || g.draw();
            } else if (r == 0) {
                acted = g.draw();
            } else if (r == 1 && g.undoCount() > 0) {
                CHECK(g.undo());
                CHECK(valid(g.state()));
                continue;
            } else if (p.n > 0) {
                const int idx = rng.below(p.n);
                // Mostly where a tap would send it (so games get somewhere),
                // sometimes anywhere at all (mostly illegal).
                const int best = bestTarget(g.state(), from, idx);
                const int to = r < 7 && best >= 0 ? best : rng.below(kPiles);
                const bool legal = canMove(g.state(), from, idx, to);
                acted = g.move(from, idx, to);
                CHECK(acted == legal);
                if (!acted) CHECK(g.state() == before);
            }
            CHECK(valid(g.state()));
            CHECK(countCards(g.state()) == 52);
            if (acted) {
                Game copy = g;
                CHECK(copy.undo());
                CHECK(copy.state() == before);
            }
            if (canAutoFinish(g.state())) {
                autos++;
                State s = g.state();
                int guard = 0;
                while (!won(s) && guard++ < 5000) CHECK(autoStep(s));
                CHECK(won(s));
                wins++;
                break;
            }
        }
    }
    printf("solitaire fuzz: %d games auto-finished\n", autos);
    (void)wins;
}

// A greedy player reaches the end of some deals (the rules can be won).
void testGreedyWins()
{
    int wins = 0;
    for (uint32_t seed = 1; seed <= 200; seed++) {
        Game g;
        g.newGame(seed, 1);
        int idle = 0;
        for (int step = 0; step < 3000 && !won(g.state()); step++) {
            if (canAutoFinish(g.state())) {
                while (g.autoStep()) CHECK(valid(g.state()));
                CHECK(won(g.state()));
                break;
            }
            const bool moved = greedyStep(g);
            if (moved) { idle = 0; continue; }
            if (++idle > 60 || !g.draw()) break;
        }
        if (won(g.state())) wins++;
        CHECK(valid(g.state()));
    }
    printf("solitaire greedy: won %d of 200 deals\n", wins);
    CHECK(wins > 0);
}

int main()
{
    testDeal();
    testMoves();
    testFlipAndScore();
    testDrawAndRecycle();
    testUndo();
    testSaveLoad();
    testAutoFinish();
    timeBonusChecks();
    testFuzz();
    testGreedyWins();
    if (fails) { printf("solitaire_test: %d FAILED\n", fails); return 1; }
    printf("solitaire_test: all passed\n");
    return 0;
}
