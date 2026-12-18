#include "games/SudokuLogic.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace sudoku {

namespace {

inline int bit(int d) { return 1 << d; }
inline int popcount(unsigned v) { return __builtin_popcount(v); }
inline int lowestDigit(unsigned m) { return __builtin_ctz(m); }
constexpr uint16_t kAll = 0x3FE;   // bits 1..9

struct Tables {
    std::array<std::array<uint8_t, 20>, 81> peers;
    std::array<std::array<uint8_t, 9>, 27> units;   // 9 rows, 9 columns, 9 boxes
    Tables()
    {
        for (int i = 0; i < 81; i++) {
            int n = 0;
            for (int j = 0; j < 81; j++)
                if (j != i && (rowOf(j) == rowOf(i) || colOf(j) == colOf(i) || boxOf(j) == boxOf(i)))
                    peers[i][n++] = (uint8_t)j;
        }
        for (int u = 0; u < 9; u++)
            for (int k = 0; k < 9; k++) {
                units[u][k] = (uint8_t)(u * 9 + k);
                units[9 + u][k] = (uint8_t)(k * 9 + u);
                units[18 + u][k] = (uint8_t)((u / 3) * 27 + (u % 3) * 3 + (k / 3) * 9 + k % 3);
            }
    }
};
const Tables& tables()
{
    static const Tables t;
    return t;
}

// --- brute-force search (counting solutions, filling a grid) ----------------

struct Search {
    Grid g{};
    uint16_t row[9] = {}, col[9] = {}, box[9] = {};
    int count = 0, limit = 1;
    Grid* out = nullptr;
    Rng* rng = nullptr;   // random digit order (making full grids)

    bool init(const Grid& start)
    {
        g = start;
        for (int i = 0; i < 81; i++) {
            const int d = g[i];
            if (!d) continue;
            if (d > 9) return false;
            const uint16_t b = (uint16_t)bit(d);
            if ((row[rowOf(i)] | col[colOf(i)] | box[boxOf(i)]) & b) return false;
            row[rowOf(i)] |= b; col[colOf(i)] |= b; box[boxOf(i)] |= b;
        }
        return true;
    }

    // True to stop (the limit was reached).
    bool run()
    {
        int best = -1, bestN = 10;
        uint16_t bestMask = 0;
        for (int i = 0; i < 81; i++) {
            if (g[i]) continue;
            const uint16_t m = (uint16_t)(kAll & ~(row[rowOf(i)] | col[colOf(i)] | box[boxOf(i)]));
            const int n = popcount(m);
            if (n < bestN) {
                best = i; bestN = n; bestMask = m;
                if (n <= 1) break;
            }
        }
        if (best < 0) {
            if (count++ == 0 && out) *out = g;
            return count >= limit;
        }
        if (bestN == 0) return false;
        int digits[9], n = 0;
        for (uint16_t m = bestMask; m; m &= (uint16_t)(m - 1)) digits[n++] = lowestDigit(m);
        if (rng)
            for (int k = n - 1; k > 0; k--) std::swap(digits[k], digits[rng->below(k + 1)]);
        const int r = rowOf(best), c = colOf(best), b = boxOf(best);
        for (int k = 0; k < n; k++) {
            const uint16_t m = (uint16_t)bit(digits[k]);
            g[best] = (uint8_t)digits[k];
            row[r] |= m; col[c] |= m; box[b] |= m;
            const bool stop = run();
            row[r] &= (uint16_t)~m; col[c] &= (uint16_t)~m; box[b] &= (uint16_t)~m;
            g[best] = 0;
            if (stop) return true;
        }
        return false;
    }
};

Grid randomFull(Rng& rng)
{
    Search s;
    Grid empty{};
    s.init(empty);
    s.rng = &rng;
    s.limit = 1;
    Grid out{};
    s.out = &out;
    s.run();
    return out;
}

// --- the logical solver used for grading ------------------------------------

struct Logic {
    Grid v{};
    uint16_t cand[81] = {};
    int left = 0;

    bool init(const Grid& g)
    {
        v = g;
        left = 0;
        for (int i = 0; i < 81; i++) {
            cand[i] = 0;
            if (v[i]) continue;
            left++;
            cand[i] = candidates(v, i);
            if (!cand[i]) return false;
        }
        return true;
    }

    void set(int i, int d)
    {
        v[i] = (uint8_t)d;
        cand[i] = 0;
        left--;
        for (uint8_t p : peers(i)) cand[p] &= (uint16_t)~bit(d);
    }

    // One naked or hidden single.
    bool singles()
    {
        for (int i = 0; i < 81; i++)
            if (!v[i] && popcount(cand[i]) == 1) { set(i, lowestDigit(cand[i])); return true; }
        const Tables& t = tables();
        for (int u = 0; u < 27; u++)
            for (int d = 1; d <= 9; d++) {
                int at = -1, n = 0;
                for (uint8_t c : t.units[u])
                    if (cand[c] & bit(d)) { at = c; n++; }
                if (n == 1) { set(at, d); return true; }
            }
        return false;
    }

    // Pointing (a box's candidates for a digit on one line clear the rest of
    // that line) and claiming (a line's candidates inside one box clear the
    // rest of the box).
    bool locked()
    {
        const Tables& t = tables();
        bool changed = false;
        for (int b = 0; b < 9; b++) {
            const auto& box = t.units[18 + b];
            for (int d = 1; d <= 9; d++) {
                int rows = 0, cols = 0, n = 0;
                for (uint8_t c : box)
                    if (cand[c] & bit(d)) { rows |= 1 << rowOf(c); cols |= 1 << colOf(c); n++; }
                if (n < 2) continue;
                if (popcount((unsigned)rows) == 1) {
                    const int r = lowestDigit((unsigned)rows);
                    for (uint8_t c : t.units[r])
                        if (boxOf(c) != b && (cand[c] & bit(d))) { cand[c] &= (uint16_t)~bit(d); changed = true; }
                }
                if (popcount((unsigned)cols) == 1) {
                    const int col = lowestDigit((unsigned)cols);
                    for (uint8_t c : t.units[9 + col])
                        if (boxOf(c) != b && (cand[c] & bit(d))) { cand[c] &= (uint16_t)~bit(d); changed = true; }
                }
            }
        }
        if (changed) return true;
        for (int u = 0; u < 18; u++)
            for (int d = 1; d <= 9; d++) {
                int boxes = 0, n = 0;
                for (uint8_t c : t.units[u])
                    if (cand[c] & bit(d)) { boxes |= 1 << boxOf(c); n++; }
                if (n < 2 || popcount((unsigned)boxes) != 1) continue;
                const int b = lowestDigit((unsigned)boxes);
                for (uint8_t c : t.units[18 + b]) {
                    const bool onLine = u < 9 ? rowOf(c) == u : colOf(c) == u - 9;
                    if (!onLine && (cand[c] & bit(d))) { cand[c] &= (uint16_t)~bit(d); changed = true; }
                }
            }
        return changed;
    }

    // Naked pairs and triples: k cells of a unit whose candidates together are
    // k digits clear those digits from the rest of the unit.
    bool nakedSubsets()
    {
        const Tables& t = tables();
        bool changed = false;
        for (int u = 0; u < 27; u++) {
            const auto& cells = t.units[u];
            uint8_t open[9];
            int n = 0;
            for (uint8_t c : cells)
                if (!v[c] && popcount(cand[c]) <= 3) open[n++] = c;
            for (int a = 0; a < n; a++)
                for (int b = a + 1; b < n; b++) {
                    const uint16_t pair = cand[open[a]] | cand[open[b]];
                    if (popcount(pair) == 2) {
                        for (uint8_t c : cells)
                            if (c != open[a] && c != open[b] && (cand[c] & pair)) { cand[c] &= (uint16_t)~pair; changed = true; }
                    }
                    for (int k = b + 1; k < n; k++) {
                        const uint16_t tri = pair | cand[open[k]];
                        if (popcount(tri) != 3) continue;
                        for (uint8_t c : cells)
                            if (c != open[a] && c != open[b] && c != open[k] && (cand[c] & tri)) {
                                cand[c] &= (uint16_t)~tri;
                                changed = true;
                            }
                    }
                }
        }
        return changed;
    }

    // Hidden pairs: two digits that fit only the same two cells of a unit
    // leave those cells with just them.
    bool hiddenPairs()
    {
        const Tables& t = tables();
        bool changed = false;
        for (int u = 0; u < 27; u++) {
            uint16_t where[10] = {};   // per digit: positions within the unit
            for (int k = 0; k < 9; k++)
                for (int d = 1; d <= 9; d++)
                    if (cand[t.units[u][k]] & bit(d)) where[d] |= (uint16_t)(1 << k);
            for (int d = 1; d <= 9; d++) {
                if (popcount(where[d]) != 2) continue;
                for (int e = d + 1; e <= 9; e++) {
                    if (where[e] != where[d]) continue;
                    const uint16_t keep = (uint16_t)(bit(d) | bit(e));
                    for (int k = 0; k < 9; k++) {
                        if (!(where[d] & (1 << k))) continue;
                        uint16_t& c = cand[t.units[u][k]];
                        if (c & ~keep) { c &= keep; changed = true; }
                    }
                }
            }
        }
        return changed;
    }

    // X-wing (size 2) and swordfish (size 3): `size` rows whose candidates
    // for a digit lie in the same `size` columns clear those columns
    // elsewhere (and the same with rows and columns swapped).
    bool fish(int size)
    {
        bool changed = false;
        for (int byCol = 0; byCol < 2; byCol++)
            for (int d = 1; d <= 9; d++) {
                uint16_t pos[9];
                int lines[9], n = 0;
                for (int a = 0; a < 9; a++) {
                    pos[a] = 0;
                    for (int b = 0; b < 9; b++) {
                        const int c = byCol ? b * 9 + a : a * 9 + b;
                        if (cand[c] & bit(d)) pos[a] |= (uint16_t)(1 << b);
                    }
                    const int k = popcount(pos[a]);
                    if (k >= 2 && k <= size) lines[n++] = a;
                }
                int pick[3];
                // Every set of `size` lines among the candidates.
                auto tryPick = [&]() {
                    uint16_t cover = 0, inPick = 0;
                    for (int k = 0; k < size; k++) { cover |= pos[pick[k]]; inPick |= (uint16_t)(1 << pick[k]); }
                    if (popcount(cover) != size) return;
                    for (int a = 0; a < 9; a++) {
                        if (inPick & (1 << a)) continue;
                        for (int b = 0; b < 9; b++) {
                            if (!(cover & (1 << b))) continue;
                            const int c = byCol ? b * 9 + a : a * 9 + b;
                            if (cand[c] & bit(d)) { cand[c] &= (uint16_t)~bit(d); changed = true; }
                        }
                    }
                };
                for (int i = 0; i < n; i++)
                    for (int j = i + 1; j < n; j++) {
                        pick[0] = lines[i]; pick[1] = lines[j];
                        if (size == 2) { tryPick(); continue; }
                        for (int k = j + 1; k < n; k++) { pick[2] = lines[k]; tryPick(); }
                    }
            }
        return changed;
    }

    static bool sees(int a, int b) { return rowOf(a) == rowOf(b) || colOf(a) == colOf(b) || boxOf(a) == boxOf(b); }

    // XY-wing: a pivot with candidates {x, y} sees a cell with {x, z} and one
    // with {y, z}; whichever way the pivot goes, one of them is z, so z goes
    // from every cell that sees both.
    bool xyWing()
    {
        bool changed = false;
        for (int p = 0; p < 81; p++) {
            if (popcount(cand[p]) != 2) continue;
            for (uint8_t a : peers(p)) {
                if (popcount(cand[a]) != 2 || popcount(cand[a] & cand[p]) != 1) continue;
                const uint16_t z = cand[a] & (uint16_t)~cand[p];
                for (uint8_t b : peers(p)) {
                    if (b <= a || popcount(cand[b]) != 2) continue;
                    if (cand[b] != ((cand[p] & (uint16_t)~cand[a]) | z)) continue;
                    for (int c = 0; c < 81; c++)
                        if (c != a && c != b && c != p && (cand[c] & z) && sees(c, a) && sees(c, b)) {
                            cand[c] &= (uint16_t)~z;
                            changed = true;
                        }
                }
            }
        }
        return changed;
    }
};

int cluesIn(const Grid& g)
{
    int n = 0;
    for (uint8_t v : g) n += v != 0;
    return n;
}

} // namespace

const char* difficultyName(int d)
{
    static const char* const kNames[] = {"Easy", "Medium", "Hard"};
    return d >= 0 && d < kDifficulties ? kNames[d] : "?";
}

uint32_t Rng::next()
{
    uint64_t z = (s += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return (uint32_t)((z ^ (z >> 31)) >> 32);
}

int Rng::below(int n) { return n <= 1 ? 0 : (int)(next() % (uint32_t)n); }

const std::array<uint8_t, 20>& peers(int i) { return tables().peers[i]; }

uint16_t candidates(const Grid& values, int i)
{
    uint16_t used = 0;
    for (uint8_t p : peers(i)) used |= (uint16_t)bit(values[p]);
    return (uint16_t)(kAll & ~used);
}

int countSolutions(const Grid& g, int limit, Grid* solution)
{
    Search s;
    if (!s.init(g)) return 0;
    s.limit = std::max(1, limit);
    s.out = solution;
    s.run();
    return s.count;
}

int grade(const Grid& puzzle)
{
    Logic l;
    if (!l.init(puzzle)) return 0;
    int level = 1;
    while (l.left > 0) {
        if (l.singles()) continue;
        if (l.locked() || l.nakedSubsets() || l.hiddenPairs()) { level = std::max(level, 2); continue; }
        if (l.fish(2) || l.xyWing() || l.fish(3)) { level = 3; continue; }
        return 4;
    }
    return level;
}

int difficultyOf(int level) { return level <= 1 ? Easy : level == 2 ? Medium : Hard; }

Puzzle generate(int difficulty, uint64_t seed)
{
    difficulty = std::clamp(difficulty, 0, kDifficulties - 1);
    Rng rng(seed ^ 0x5D0C1ull);
    // Easy puzzles keep a few more clues: removing stops at this many.
    const int floor = difficulty == Easy ? 36 : 0;
    const int kAttempts = difficulty == Hard ? 250 : 80;
    Puzzle best;
    int bestMiss = 1 << 30;
    for (int attempt = 1; attempt <= kAttempts; attempt++) {
        const Grid sol = randomFull(rng);
        Grid p = sol;
        // Cells come out in symmetric pairs (i and 80 - i) in random order.
        int order[41];
        for (int k = 0; k < 41; k++) order[k] = k;
        for (int k = 40; k > 0; k--) std::swap(order[k], order[rng.below(k + 1)]);
        int clues = 81;
        for (int k = 0; k < 41; k++) {
            const int a = order[k], b = 80 - a;
            const int gone = a == b ? 1 : 2;
            if (floor && clues - gone < floor) continue;
            const uint8_t va = p[a], vb = p[b];
            p[a] = 0; p[b] = 0;
            bool keep = countSolutions(p, 2) == 1;
            if (keep && difficulty == Easy) keep = grade(p) == 1;
            else if (keep && difficulty == Medium) keep = grade(p) <= 2;
            else if (keep) keep = grade(p) <= 3;   // Hard: no trial and error
            if (keep) clues -= gone;
            else { p[a] = va; p[b] = vb; }
        }
        const int level = grade(p);
        // How far this one is from what was asked (0 = a match).
        const int got = difficultyOf(level);
        int miss = std::abs(got - difficulty) * 100;
        if (difficulty == Easy && clues > 40) miss += clues - 40;
        if (miss < bestMiss) {
            bestMiss = miss;
            best.givens = p;
            best.solution = sol;
            best.level = level;
            best.clues = clues;
        }
        best.attempts = attempt;
        if (miss == 0) break;
    }
    best.difficulty = difficulty;
    return best;
}

int hintCell(const Grid& values, const Grid& solution)
{
    Grid v = values;
    for (int i = 0; i < 81; i++)
        if (v[i] && v[i] != solution[i]) v[i] = 0;
    uint16_t cand[81];
    int fewest = -1, fewestN = 10;
    for (int i = 0; i < 81; i++) {
        cand[i] = 0;
        if (v[i]) continue;
        cand[i] = candidates(v, i);
        const int n = popcount(cand[i]);
        if (n == 1) return i;
        if (n < fewestN) { fewest = i; fewestN = n; }
    }
    if (fewest < 0) return -1;
    const Tables& t = tables();
    for (int u = 0; u < 27; u++)
        for (int d = 1; d <= 9; d++) {
            int at = -1, n = 0;
            for (uint8_t c : t.units[u])
                if (cand[c] & bit(d)) { at = c; n++; }
            if (n == 1) return at;
        }
    return fewest;
}

// --- Game ------------------------------------------------------------------------

void Game::start(const Puzzle& p)
{
    givens = p.givens;
    solution = p.solution;
    difficulty = p.difficulty;
    restart();
}

void Game::restart()
{
    values = givens;
    notes.fill(0);
    mistakes = 0;
    hints = 0;
    seconds = 0;
    undo_.clear();
}

bool Game::conflict(int i) const
{
    const uint8_t d = values[i];
    if (!d) return false;
    for (uint8_t p : peers(i))
        if (values[p] == d) return true;
    return false;
}

int Game::count(int digit) const
{
    int n = 0;
    for (uint8_t v : values) n += v == digit;
    return n;
}

int Game::filled() const { return cluesIn(values); }

void Game::push()
{
    if (undo_.size() >= kUndoMax) undo_.erase(undo_.begin());
    undo_.push_back(Snap{values, notes});
}

Game::Move Game::place(int i, int d)
{
    if (i < 0 || i >= 81 || d < 1 || d > 9 || isGiven(i)) return Move::None;
    push();
    if (values[i] == d) {   // the same digit again: take it out
        values[i] = 0;
        return Move::Placed;
    }
    values[i] = (uint8_t)d;
    notes[i] = 0;
    if (autoNotes)
        for (uint8_t p : peers(i)) notes[p] &= (uint16_t)~bit(d);
    if (d != solution[i]) { mistakes++; return Move::Wrong; }
    return solved() ? Move::Solved : Move::Placed;
}

bool Game::toggleNote(int i, int d)
{
    if (i < 0 || i >= 81 || d < 1 || d > 9 || isGiven(i) || values[i]) return false;
    push();
    notes[i] ^= (uint16_t)bit(d);
    return true;
}

bool Game::erase(int i)
{
    if (i < 0 || i >= 81 || isGiven(i) || (!values[i] && !notes[i])) return false;
    push();
    values[i] = 0;
    notes[i] = 0;
    return true;
}

int Game::hint(int i)
{
    if (i < 0 || i >= 81 || values[i] == solution[i]) i = hintCell(values, solution);
    if (i < 0) return -1;
    push();
    values[i] = solution[i];
    notes[i] = 0;
    if (autoNotes)
        for (uint8_t p : peers(i)) notes[p] &= (uint16_t)~bit(solution[i]);
    hints++;
    return i;
}

bool Game::undo()
{
    if (undo_.empty()) return false;
    values = undo_.back().values;
    notes = undo_.back().notes;
    undo_.pop_back();
    return true;
}

std::string toString(const Grid& g)
{
    std::string s(81, '0');
    for (int i = 0; i < 81; i++) s[i] = (char)('0' + g[i]);
    return s;
}

bool fromString(const std::string& s, Grid& g)
{
    if (s.size() != 81) return false;
    for (int i = 0; i < 81; i++) {
        if (s[i] < '0' || s[i] > '9') return false;
        g[i] = (uint8_t)(s[i] - '0');
    }
    return true;
}

std::string Game::save() const
{
    std::string out = "sudoku 1\n";
    char line[64];
    snprintf(line, sizeof line, "d %d\nm %d\nh %d\nt %.1f\na %d\n", difficulty, mistakes, hints, seconds, autoNotes ? 1 : 0);
    out += line;
    out += "g " + toString(givens) + "\n";
    out += "s " + toString(solution) + "\n";
    out += "v " + toString(values) + "\n";
    out += "n ";
    for (uint16_t n : notes) {
        snprintf(line, sizeof line, "%03x", n & kAll);
        out += line;
    }
    out += "\n";
    return out;
}

bool Game::load(const std::string& text)
{
    if (text.compare(0, 9, "sudoku 1\n") != 0) return false;
    Game g;
    bool haveG = false, haveS = false, haveV = false, haveN = false;
    size_t at = 9;
    while (at < text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        const std::string line = text.substr(at, end - at);
        at = end + 1;
        if (line.size() < 3 || line[1] != ' ') continue;
        const std::string val = line.substr(2);
        switch (line[0]) {
        case 'd': g.difficulty = std::clamp(atoi(val.c_str()), 0, kDifficulties - 1); break;
        case 'm': g.mistakes = std::max(0, atoi(val.c_str())); break;
        case 'h': g.hints = std::max(0, atoi(val.c_str())); break;
        case 't': g.seconds = std::max(0.0, atof(val.c_str())); break;
        case 'a': g.autoNotes = val != "0"; break;
        case 'g': haveG = fromString(val, g.givens); break;
        case 's': haveS = fromString(val, g.solution); break;
        case 'v': haveV = fromString(val, g.values); break;
        case 'n':
            if (val.size() != 81 * 3) break;
            haveN = true;
            for (int i = 0; i < 81; i++) {
                char* stop = nullptr;
                const std::string h = val.substr((size_t)i * 3, 3);
                const long n = strtol(h.c_str(), &stop, 16);
                if (*stop) { haveN = false; break; }
                g.notes[i] = (uint16_t)(n & kAll);
            }
            break;
        default: break;
        }
    }
    if (!haveG || !haveS || !haveV) return false;
    // The solution must be a finished, valid grid holding the givens, and
    // the entries must keep the givens.
    for (int i = 0; i < 81; i++) {
        if (!g.solution[i]) return false;
        if (g.givens[i] && (g.givens[i] != g.solution[i] || g.values[i] != g.givens[i])) return false;
    }
    if (countSolutions(g.solution, 1) != 1) return false;
    if (!haveN) g.notes.fill(0);
    *this = g;
    return true;
}

games::Hub hubSummary(const Game* playing, const double best[kDifficulties], const int solved[kDifficulties])
{
    games::Hub h;
    int total = 0;
    for (int d = 0; d < kDifficulties; d++) total += solved[d];
    char buf[64];
    if (playing) {
        snprintf(buf, sizeof buf, "%s in progress \u00B7 %d of 81", difficultyName(playing->difficulty), playing->filled());
        h.status = buf;
    } else {
        h.status = total ? "Solved " + games::hubNumber(total) : "Not played yet";
    }
    if (total) h.lines.push_back("Solved " + games::hubCount(total, "puzzle", "puzzles"));
    if (playing)
        h.lines.push_back(std::string("Puzzle in progress: ") + difficultyName(playing->difficulty) + ", " +
                          games::hubClock(playing->seconds));
    for (int d = 0; d < kDifficulties && (int)h.lines.size() < games::kHubLines; d++) {
        if (!solved[d]) continue;
        std::string line = std::string(difficultyName(d)) + ": ";
        if (best[d] > 0) line += "best " + games::hubClock(best[d]) + ", ";
        h.lines.push_back(line + games::hubNumber(solved[d]) + " solved");
    }
    return h;
}

} // namespace sudoku
