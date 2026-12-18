#include "games/SolitaireLogic.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace sol {

bool State::operator==(const State& o) const
{
    if (draw != o.draw || score != o.score || moves != o.moves || passes != o.passes) return false;
    for (int i = 0; i < kPiles; i++) {
        const Pile &a = p[i], &b = o.p[i];
        if (a.n != b.n || a.down != b.down || memcmp(a.c, b.c, a.n) != 0) return false;
    }
    return true;
}

int recyclePenalty(int draw) { return draw == 3 ? 20 : 100; }

int timeBonus(int seconds) { return seconds >= 30 ? 700000 / seconds : 0; }

namespace {
void addScore(State& s, int d) { s.score = std::max(0, s.score + d); }

// The top card of a tableau column turned over once uncovered.
void flipTop(State& s, int pile)
{
    Pile& p = s.p[pile];
    if (isTableau(pile) && p.n > 0 && p.down >= p.n) {
        p.down = (uint8_t)(p.n - 1);
        addScore(s, kFlip);
    }
}

bool stacksOnTableau(int card, int onto)
{
    return isRed(card) != isRed(onto) && rankOf(onto) == rankOf(card) + 1;
}
} // namespace

State deal(uint32_t seed, int draw)
{
    State s;
    s.draw = (uint8_t)(draw == 3 ? 3 : 1);
    uint8_t deck[kCards];
    for (int i = 0; i < kCards; i++) deck[i] = (uint8_t)i;
    Rng rng(seed);
    for (int i = kCards - 1; i > 0; i--) std::swap(deck[i], deck[rng.below(i + 1)]);
    int k = 0;
    for (int col = 0; col < 7; col++) {
        Pile& p = s.p[kTab0 + col];
        for (int j = 0; j <= col; j++) p.c[p.n++] = deck[k++];
        p.down = (uint8_t)col;
    }
    Pile& st = s.p[kStock];
    while (k < kCards) st.c[st.n++] = deck[k++];
    return s;
}

bool isRun(const State& s, int from, int index)
{
    if (from < 0 || from >= kPiles || from == kStock) return false;
    const Pile& p = s.p[from];
    if (index < 0 || index >= p.n) return false;
    if (!isTableau(from)) return index == p.n - 1;
    if (!p.faceUp(index)) return false;
    for (int i = index; i + 1 < p.n; i++)
        if (!stacksOnTableau(p.c[i + 1], p.c[i])) return false;
    return true;
}

bool canMove(const State& s, int from, int index, int to)
{
    if (to == from || to < 0 || to >= kPiles || to == kStock || to == kWaste) return false;
    if (!isRun(s, from, index)) return false;
    const Pile& src = s.p[from];
    const int card = src.c[index];
    const Pile& dst = s.p[to];
    if (isFoundation(to)) {
        if (index != src.n - 1) return false;   // one card at a time
        if (dst.n == 0) return rankOf(card) == 0;
        return suitOf(dst.top()) == suitOf(card) && rankOf(card) == rankOf(dst.top()) + 1;
    }
    if (dst.n == 0) return rankOf(card) == 12;
    return stacksOnTableau(card, dst.top());
}

bool move(State& s, int from, int index, int to)
{
    if (!canMove(s, from, index, to)) return false;
    Pile& src = s.p[from];
    Pile& dst = s.p[to];
    const int count = src.n - index;
    memcpy(dst.c + dst.n, src.c + index, (size_t)count);
    dst.n = (uint8_t)(dst.n + count);
    memset(src.c + index, 0, (size_t)count);
    src.n = (uint8_t)index;
    if (src.down > src.n) src.down = src.n;
    if (isFoundation(to)) addScore(s, kToFoundation);
    else if (from == kWaste) addScore(s, kWasteToTab);
    else if (isFoundation(from)) addScore(s, kFoundToTab);
    flipTop(s, from);
    s.moves++;
    return true;
}

bool canDraw(const State& s) { return s.p[kStock].n > 0 || s.p[kWaste].n > 0; }

bool draw(State& s)
{
    Pile& st = s.p[kStock];
    Pile& w = s.p[kWaste];
    if (st.n > 0) {
        const int k = std::min<int>(s.draw, st.n);
        for (int i = 0; i < k; i++) {
            w.c[w.n++] = st.c[st.n - 1];
            st.c[--st.n] = 0;
        }
    } else if (w.n > 0) {
        // The waste turned over: its top card becomes the stock's bottom.
        for (int i = 0; i < w.n; i++) st.c[i] = w.c[w.n - 1 - i];
        st.n = w.n;
        memset(w.c, 0, w.n);
        w.n = 0;
        s.passes++;
        addScore(s, -recyclePenalty(s.draw));
    } else {
        return false;
    }
    s.moves++;
    return true;
}

int foundationFor(const State& s, int card)
{
    int empty = -1;
    for (int f = kFound0; f < kFound0 + 4; f++) {
        const Pile& p = s.p[f];
        if (p.n == 0) {
            if (empty < 0 && rankOf(card) == 0) empty = f;
        } else if (suitOf(p.top()) == suitOf(card) && rankOf(card) == rankOf(p.top()) + 1) {
            return f;
        }
    }
    return empty;
}

int bestTarget(const State& s, int from, int index)
{
    if (!isRun(s, from, index)) return -1;
    const Pile& src = s.p[from];
    if (index == src.n - 1 && !isFoundation(from)) {
        const int f = foundationFor(s, src.c[index]);
        if (f >= 0) return f;
    }
    // Columns with cards first, nearest to the right of the source first.
    int empty = -1;
    for (int k = 1; k <= 7; k++) {
        const int t = kTab0 + ((isTableau(from) ? from - kTab0 : -1) + k + 7) % 7;
        if (t == from || !canMove(s, from, index, t)) continue;
        if (s.p[t].n > 0) return t;
        // A king alone at the bottom of its column gains nothing by moving.
        if (empty < 0 && !(isTableau(from) && index == 0 && src.down == 0)) empty = t;
    }
    return empty;
}

bool won(const State& s) { return foundationCards(s) == kCards; }

int foundationCards(const State& s)
{
    int n = 0;
    for (int f = kFound0; f < kFound0 + 4; f++) n += s.p[f].n;
    return n;
}

bool autoStep(State& s)
{
    // The lowest-ranked top card that can go up.
    int bestPile = -1, bestRank = 99;
    for (int pile = kWaste; pile < kPiles; pile++) {
        if (isFoundation(pile)) continue;
        const Pile& p = s.p[pile];
        if (p.n == 0) continue;
        const int card = p.top();
        if (rankOf(card) < bestRank && foundationFor(s, card) >= 0) {
            bestRank = rankOf(card);
            bestPile = pile;
        }
    }
    if (bestPile >= 0) return move(s, bestPile, s.p[bestPile].n - 1, foundationFor(s, s.p[bestPile].top()));
    return draw(s);
}

bool canAutoFinish(const State& s)
{
    if (won(s)) return false;
    for (int t = kTab0; t < kPiles; t++)
        if (s.p[t].down > 0) return false;
    // Play it out on a copy; give up after the stock has gone round without
    // anything going up.
    State c = s;
    int idle = 0;
    for (int guard = 0; guard < 4000; guard++) {
        if (won(c)) return true;
        const int before = foundationCards(c);
        if (!autoStep(c)) return false;
        if (foundationCards(c) > before) idle = 0;
        else if (++idle > 2 * (c.p[kStock].n + c.p[kWaste].n) + 2) return false;
    }
    return false;
}

bool valid(const State& s)
{
    if (s.draw != 1 && s.draw != 3) return false;
    if (s.score < 0 || s.moves < 0 || s.passes < 0) return false;
    bool seen[kCards] = {};
    int total = 0;
    for (int i = 0; i < kPiles; i++) {
        const Pile& p = s.p[i];
        if (p.n > kCards || p.down > p.n) return false;
        if (!isTableau(i) && p.down != 0) return false;
        if (isTableau(i) && p.n > 0 && p.down == p.n) return false;   // the top card is face up
        for (int k = 0; k < p.n; k++) {
            if (p.c[k] >= kCards || seen[p.c[k]]) return false;
            seen[p.c[k]] = true;
            total++;
        }
        if (isFoundation(i))
            for (int k = 0; k < p.n; k++)
                if (rankOf(p.c[k]) != k || suitOf(p.c[k]) != suitOf(p.c[0])) return false;
        if (isTableau(i))
            for (int k = p.down; k + 1 < p.n; k++)
                if (!stacksOnTableau(p.c[k + 1], p.c[k])) return false;
    }
    return total == kCards;
}

// "<draw>,<score>,<moves>,<passes>|<down>.<cards>|..." with each card one
// character from 'A' (card 0) on.
std::string encode(const State& s)
{
    char head[48];
    snprintf(head, sizeof head, "%d,%d,%d,%d", s.draw, s.score, s.moves, s.passes);
    std::string out = head;
    for (int i = 0; i < kPiles; i++) {
        out += '|';
        out += std::to_string(s.p[i].down);
        out += '.';
        for (int k = 0; k < s.p[i].n; k++) out += (char)('A' + s.p[i].c[k]);
    }
    return out;
}

bool decode(const std::string& text, State& out)
{
    State s;
    int draw = 0;
    if (sscanf(text.c_str(), "%d,%d,%d,%d", &draw, &s.score, &s.moves, &s.passes) != 4) return false;
    s.draw = (uint8_t)(draw == 3 ? 3 : draw == 1 ? 1 : 0);
    size_t pos = text.find('|');
    for (int i = 0; i < kPiles; i++) {
        if (pos == std::string::npos || text[pos] != '|') return false;
        pos++;
        const size_t dot = text.find('.', pos);
        if (dot == std::string::npos || dot == pos || dot - pos > 2) return false;
        int down = 0;
        for (size_t k = pos; k < dot; k++) {
            if (text[k] < '0' || text[k] > '9') return false;
            down = down * 10 + (text[k] - '0');
        }
        pos = dot + 1;
        Pile& p = s.p[i];
        while (pos < text.size() && text[pos] != '|') {
            const int c = text[pos] - 'A';
            if (c < 0 || c >= kCards || p.n >= kCards) return false;
            p.c[p.n++] = (uint8_t)c;
            pos++;
        }
        if (down > p.n) return false;
        p.down = (uint8_t)down;
    }
    if (pos != text.size() || !valid(s)) return false;
    out = s;
    return true;
}

// --------------------------------------------------------------------- Game

void Game::newGame(uint32_t seed, int draw)
{
    seed_ = seed;
    cur_ = deal(seed, draw);
    undoN_ = 0;
    undoHead_ = 0;
}

void Game::push()
{
    if (undo_.empty()) undo_.resize(kUndoMax);
    undo_[undoHead_] = cur_;
    undoHead_ = (undoHead_ + 1) % kUndoMax;
    if (undoN_ < kUndoMax) undoN_++;
}

bool Game::move(int from, int index, int to)
{
    if (!canMove(cur_, from, index, to)) return false;
    push();
    return sol::move(cur_, from, index, to);
}

bool Game::draw()
{
    if (!canDraw(cur_)) return false;
    push();
    return sol::draw(cur_);
}

bool Game::autoStep()
{
    State next = cur_;
    if (!sol::autoStep(next)) return false;
    push();
    cur_ = next;
    return true;
}

bool Game::undo()
{
    if (undoN_ == 0) return false;
    undoHead_ = (undoHead_ + kUndoMax - 1) % kUndoMax;
    undoN_--;
    cur_ = undo_[undoHead_];
    return true;
}

// Lines: "solitaire 1", the seed, the state, then the undo steps oldest first.
std::string Game::save() const
{
    std::string out = "solitaire 1\n" + std::to_string(seed_) + "\n" + encode(cur_) + "\n";
    for (int i = 0; i < undoN_; i++) {
        const int k = (undoHead_ - undoN_ + i + kUndoMax * 2) % kUndoMax;
        out += encode(undo_[k]);
        out += '\n';
    }
    return out;
}

bool Game::load(const std::string& text)
{
    std::vector<std::string> lines;
    size_t pos = 0;
    while (pos < text.size()) {
        size_t nl = text.find('\n', pos);
        if (nl == std::string::npos) nl = text.size();
        lines.push_back(text.substr(pos, nl - pos));
        pos = nl + 1;
    }
    if (lines.size() < 3 || lines[0] != "solitaire 1") return false;
    char* end = nullptr;
    const unsigned long seed = strtoul(lines[1].c_str(), &end, 10);
    if (!end || *end) return false;
    State cur;
    if (!decode(lines[2], cur)) return false;
    // Undo steps that don't read are dropped (the game itself still loads).
    std::vector<State> steps;
    for (size_t i = 3; i < lines.size(); i++) {
        State st;
        if (decode(lines[i], st)) steps.push_back(st);
        else steps.clear();
    }
    if ((int)steps.size() > kUndoMax) steps.erase(steps.begin(), steps.end() - kUndoMax);
    seed_ = (uint32_t)seed;
    cur_ = cur;
    undoN_ = 0;
    undoHead_ = 0;
    for (const State& st : steps) {
        State keep = cur_;
        cur_ = st;
        push();
        cur_ = keep;
    }
    return true;
}

} // namespace sol
