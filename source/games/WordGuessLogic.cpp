#include "games/WordGuessLogic.hpp"

#include <algorithm>
#include <cstring>

#include "beam/MiniJson.hpp"

namespace wordguess {

namespace {
#include "games/WordGuessWords.inc"

constexpr int kAnswerN = (int)(sizeof kAnswers - 1) / kLen;
constexpr int kGuessN = (int)(sizeof kGuesses - 1) / kLen;
static_assert((sizeof kAnswers - 1) % kLen == 0, "answers are 5 letters each");
static_assert((sizeof kGuesses - 1) % kLen == 0, "guesses are 5 letters each");

bool isLetters(const std::string& w)
{
    if ((int)w.size() != kLen) return false;
    for (char c : w)
        if (c < 'a' || c > 'z') return false;
    return true;
}

// Binary search in a sorted run of fixed-width words.
bool findSorted(const char* list, int n, const char* w)
{
    int lo = 0, hi = n - 1;
    while (lo <= hi) {
        const int mid = (lo + hi) / 2;
        const int c = memcmp(list + mid * kLen, w, kLen);
        if (c == 0) return true;
        if (c < 0) lo = mid + 1;
        else hi = mid - 1;
    }
    return false;
}

uint32_t mix(uint32_t x)
{
    x ^= x >> 16; x *= 0x7feb352dU;
    x ^= x >> 15; x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}
} // namespace

void score(const char* guess, const char* answer, Mark out[kLen])
{
    int left[26] = {0};   // answer letters not matched in place
    for (int i = 0; i < kLen; i++) {
        if (guess[i] == answer[i]) out[i] = Correct;
        else {
            out[i] = Absent;
            const int a = answer[i] - 'a';
            if (a >= 0 && a < 26) left[a]++;
        }
    }
    for (int i = 0; i < kLen; i++) {
        if (out[i] == Correct) continue;
        const int g = guess[i] - 'a';
        if (g >= 0 && g < 26 && left[g] > 0) {
            out[i] = Present;
            left[g]--;
        }
    }
}

// ---------------------------------------------------------------- word lists

int answerCount() { return kAnswerN; }
std::string answerAt(int i) { return std::string(kAnswers + i * kLen, kLen); }
int guessCount() { return kGuessN; }
std::string guessAt(int i) { return std::string(kGuesses + i * kLen, kLen); }

bool isWord(const std::string& w)
{
    return isLetters(w) && findSorted(kGuesses, kGuessN, w.c_str());
}

bool isAnswer(const std::string& w)
{
    if (!isLetters(w)) return false;
    for (int i = 0; i < kAnswerN; i++)
        if (memcmp(kAnswers + i * kLen, w.data(), kLen) == 0) return true;
    return false;
}

long dayNumber(int packed)
{
    // Days from civil (H. Hinnant's algorithm), 1970-01-01 = 0.
    int y = packed / 10000;
    const int m = packed / 100 % 100, d = packed % 100;
    y -= m <= 2;
    const long era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (long)doe - 719468;
}

int dailyIndex(int packed)
{
    const long n = dayNumber(packed) % kAnswerN;
    return (int)(n < 0 ? n + kAnswerN : n);
}

std::string dailyWord(int packed) { return answerAt(dailyIndex(packed)); }

std::string practiceWord(uint32_t seed, const std::string& avoid)
{
    std::string w = answerAt((int)(mix(seed) % kAnswerN));
    if (w == avoid) w = answerAt((int)((mix(seed) + 1) % kAnswerN));
    return w;
}

// ---------------------------------------------------------------- game

void Game::start(const std::string& word, int forDate)
{
    answer = word;
    date = forDate;
    guesses.clear();
    typing.clear();
}

bool Game::type(char c)
{
    if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    if (c < 'a' || c > 'z' || !active() || over() || (int)typing.size() >= kLen) return false;
    typing += c;
    return true;
}

bool Game::erase()
{
    if (typing.empty() || over()) return false;
    typing.pop_back();
    return true;
}

Game::Submit Game::submit()
{
    if (!active() || over()) return AlreadyOver;
    if ((int)typing.size() < kLen) return TooShort;
    if (!isWord(typing)) return NotWord;
    guesses.push_back(typing);
    typing.clear();
    return Added;
}

void Game::marks(int row, Mark out[kLen]) const
{
    if (row < 0 || row >= (int)guesses.size() || answer.size() != (size_t)kLen) {
        for (int i = 0; i < kLen; i++) out[i] = Unknown;
        return;
    }
    score(guesses[row].c_str(), answer.c_str(), out);
}

void Game::letterMarks(Mark out[26]) const
{
    for (int i = 0; i < 26; i++) out[i] = Unknown;
    for (int r = 0; r < (int)guesses.size(); r++) {
        Mark m[kLen];
        marks(r, m);
        for (int i = 0; i < kLen; i++) {
            const int c = guesses[r][i] - 'a';
            if (c >= 0 && c < 26 && m[i] > out[c]) out[c] = m[i];
        }
    }
}

// ---------------------------------------------------------------- stats

void Stats::record(bool won, int guessesUsed, int date)
{
    if (date && date == lastDate) return;   // a day's word counts once
    played++;
    if (won) {
        wins++;
        if (guessesUsed >= 1 && guessesUsed <= kRows) dist[guessesUsed - 1]++;
        const bool continues = !date || (lastDate && dayNumber(date) - dayNumber(lastDate) == 1);
        streak = continues ? streak + 1 : 1;
        best = std::max(best, streak);
    } else {
        streak = 0;
    }
    if (date) lastDate = date;
}

int Stats::currentStreak(int today) const
{
    if (!lastDate || !today) return streak;
    return dayNumber(today) - dayNumber(lastDate) > 1 ? 0 : streak;
}

// ---------------------------------------------------------------- save file

namespace {
using beam::mj::ObjWriter;
using beam::mj::Value;

std::string gameJson(const Game& g)
{
    std::string arr = "[";
    for (size_t i = 0; i < g.guesses.size(); i++) arr += (i ? "," : "") + beam::mj::quote(g.guesses[i]);
    arr += "]";
    return ObjWriter().add("answer", g.answer).add("date", g.date).raw("guesses", arr).add("typing", g.typing).done();
}

std::string statsJson(const Stats& s)
{
    std::string arr = "[";
    for (int i = 0; i < kRows; i++) arr += (i ? "," : "") + std::to_string(s.dist[i]);
    arr += "]";
    return ObjWriter()
        .add("played", s.played).add("wins", s.wins).add("streak", s.streak).add("best", s.best)
        .add("lastDate", s.lastDate).raw("dist", arr).done();
}

int clampInt(long long v, int lo, int hi) { return (int)std::min<long long>(std::max<long long>(v, lo), hi); }

void readGame(const Value* v, Game& g)
{
    g = Game();
    if (!v || v->type != Value::Obj) return;
    const std::string answer = v->str("answer");
    if (!isWord(answer)) return;
    g.answer = answer;
    g.date = clampInt(v->num("date"), 0, 99991231);
    if (const Value* a = v->get("guesses"); a && a->type == Value::Arr) {
        for (const Value& x : a->arr) {
            if (x.type != Value::Str || !isWord(x.s) || g.over()) break;
            g.guesses.push_back(x.s);
        }
    }
    for (char c : v->str("typing"))
        if (!g.type(c)) break;
}

void readStats(const Value* v, Stats& s)
{
    s = Stats();
    if (!v || v->type != Value::Obj) return;
    s.played = clampInt(v->num("played"), 0, 1000000);
    s.wins = clampInt(v->num("wins"), 0, s.played);
    s.streak = clampInt(v->num("streak"), 0, s.wins);
    s.best = clampInt(v->num("best"), s.streak, s.wins);
    s.lastDate = clampInt(v->num("lastDate"), 0, 99991231);
    if (const Value* a = v->get("dist"); a && a->type == Value::Arr)
        for (int i = 0; i < kRows && i < (int)a->arr.size(); i++)
            if (a->arr[i].type == Value::Num) s.dist[i] = clampInt(a->arr[i].n, 0, s.wins);
}
} // namespace

std::string toJson(const Save& s, const std::string& hub)
{
    ObjWriter w;
    w
        .add("version", 1)
        .add("mode", s.mode)
        .add("highContrast", s.highContrast)
        .add("write", s.write)
        .raw("daily", gameJson(s.daily))
        .raw("practice", gameJson(s.practice))
        .raw("dailyStats", statsJson(s.dailyStats))
        .raw("practiceStats", statsJson(s.practiceStats));
    if (!hub.empty()) w.raw("hub", hub);
    return w.done();
}

bool fromJson(const std::string& text, Save& out)
{
    out = Save();
    Value root;
    if (!beam::mj::parse(text, root) || root.type != Value::Obj) return false;
    out.mode = root.num("mode") == 1 ? 1 : 0;
    out.highContrast = root.boolean("highContrast");
    out.write = root.boolean("write");
    readGame(root.get("daily"), out.daily);
    readGame(root.get("practice"), out.practice);
    out.practice.date = 0;
    readStats(root.get("dailyStats"), out.dailyStats);
    readStats(root.get("practiceStats"), out.practiceStats);
    out.practiceStats.lastDate = 0;
    return true;
}

games::Hub hubSummary(const Save& s, int today)
{
    games::Hub h;
    const Game& d = s.daily;
    const int used = (int)d.guesses.size();
    if (!d.active() || d.date != today || (!used && !d.over())) h.status = "New word today";
    else if (d.won()) h.status = "Today's word solved in " + std::to_string(used);
    else if (d.lost()) h.status = "Today's word: not solved";
    else h.status = "Today's word: " + games::hubCount(kRows - used, "try", "tries") + " left";
    const Stats& ds = s.dailyStats;
    if (ds.played) {
        h.lines.push_back("Daily streak: " + games::hubCount(ds.currentStreak(today), "day", "days"));
        h.lines.push_back("Best streak: " + games::hubCount(ds.best, "day", "days"));
        h.lines.push_back("Won " + std::to_string(ds.winPercent()) + "% of " +
                          games::hubCount(ds.played, "daily word", "daily words"));
    }
    const Stats& ps = s.practiceStats;
    if (ps.played) h.lines.push_back("Practice: won " + games::hubNumber(ps.wins) + " of " + games::hubNumber(ps.played));
    return h;
}

std::string hubJson(const Save& s, int today, int tomorrow)
{
    auto obj = [&](const games::Hub& h) {
        std::string arr = "[";
        for (size_t i = 0; i < h.lines.size(); i++) arr += (i ? "," : "") + beam::mj::quote(h.lines[i]);
        arr += "]";
        return ObjWriter().add("status", h.status).raw("lines", arr);
    };
    return obj(hubSummary(s, today)).add("date", today).raw("later", obj(hubSummary(s, tomorrow)).done()).done();
}

} // namespace wordguess
