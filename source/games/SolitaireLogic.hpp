#pragma once
// Klondike solitaire: the rules, dealing, undo, auto-finish and the save
// format. Pure logic with no 3DS dependencies (unit-tested on the PC, see
// tests/solitaire_test.cpp); SolitaireScene draws it and handles input.
//
// Cards are numbers 0..51: suit * 13 + rank, rank 0 = ace ... 12 = king,
// suits spades, hearts, diamonds, clubs (hearts and diamonds are red).
// Piles: the stock (face down), the waste (face up), four foundations
// (built up by suit from the ace, any suit on any empty one) and seven
// tableau columns (built down in alternating colours; only a king on an
// empty column), each with some face-down cards under its face-up ones.

#include <cstdint>
#include <string>
#include <vector>

namespace sol {

constexpr int kCards = 52;
constexpr int kStock = 0, kWaste = 1, kFound0 = 2, kTab0 = 6, kPiles = 13;
constexpr int kUndoMax = 200;

inline int suitOf(int card) { return card / 13; }
inline int rankOf(int card) { return card % 13; }
inline bool isRed(int card) { int s = suitOf(card); return s == 1 || s == 2; }
inline bool isFoundation(int pile) { return pile >= kFound0 && pile < kFound0 + 4; }
inline bool isTableau(int pile) { return pile >= kTab0 && pile < kPiles; }

struct Pile {
    uint8_t n = 0;      // cards, c[0] at the bottom
    uint8_t down = 0;   // tableau: how many of the bottom cards are face down
    uint8_t c[kCards] = {};
    int top() const { return n ? c[n - 1] : -1; }
    bool faceUp(int i) const { return i >= down; }
};

struct State {
    Pile p[kPiles];
    uint8_t draw = 1;     // cards turned from the stock at a time: 1 or 3
    int score = 0;
    int moves = 0;
    int passes = 0;       // times the waste went back to the stock
    bool operator==(const State& o) const;
    bool operator!=(const State& o) const { return !(*this == o); }
};

// Scoring (never below zero).
constexpr int kWasteToTab = 5, kToFoundation = 10, kFoundToTab = -15, kFlip = 5;
int recyclePenalty(int draw);          // 100 for draw 1, 20 for draw 3
int timeBonus(int seconds);            // on a win: 700000 / seconds after 30 s

// A small, portable PRNG (the same deal from a seed everywhere).
struct Rng {
    uint32_t s;
    explicit Rng(uint32_t seed) : s(seed ? seed : 0x9E3779B9u) {}
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    int below(int n) { return (int)(next() % (uint32_t)n); }
};

State deal(uint32_t seed, int draw);

// Moving the cards of `from` from index `index` up (a run) onto `to`.
bool isRun(const State& s, int from, int index);   // movable as a unit
bool canMove(const State& s, int from, int index, int to);
bool move(State& s, int from, int index, int to);   // false (unchanged) if illegal
// Stock: turn 1 or 3 cards onto the waste, or, with the stock empty, put
// the waste back. False if both are empty.
bool canDraw(const State& s);
bool draw(State& s);
// Where a tap sends the card(s): a foundation first (top cards only), then a
// tableau column with cards, then an empty column (kings). -1 if none.
int bestTarget(const State& s, int from, int index);
int foundationFor(const State& s, int card);   // a foundation that takes it, or -1

bool won(const State& s);
int foundationCards(const State& s);
// Every tableau card is face up and auto-finish can play the rest out.
bool canAutoFinish(const State& s);
// One step of auto-finish: the lowest card that can go to a foundation does,
// else the stock is turned. False when nothing can be done.
bool autoStep(State& s);

// All 52 cards exactly once, foundations in order, face-up tableau cards in
// runs, counts in range.
bool valid(const State& s);

std::string encode(const State& s);
bool decode(const std::string& text, State& out);

// A game with its undo history (capped at kUndoMax steps).
class Game {
public:
    Game() { newGame(1, 1); }
    void newGame(uint32_t seed, int draw);

    const State& state() const { return cur_; }
    uint32_t seed() const { return seed_; }

    bool move(int from, int index, int to);
    bool draw();
    bool autoStep();
    bool undo();
    int undoCount() const { return undoN_; }
    void clearUndo() { undoN_ = 0; }

    // A step taken since the deal (for the played-games count).
    bool started() const { return cur_.moves > 0 || undoN_ > 0; }

    std::string save() const;
    bool load(const std::string& text);

private:
    void push();
    State cur_;
    uint32_t seed_ = 1;
    std::vector<State> undo_;   // ring buffer
    int undoHead_ = 0, undoN_ = 0;
};

} // namespace sol
