// Host-side unit tests for the Word guess game's rules, word lists, stats and
// save file. Run: tools/test.sh (from the repo root: it reads the blocklist
// in tools/gen_words5.py).
#include "games/WordGuessLogic.hpp"
#include "beam/MiniJson.hpp"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <set>
#include <sstream>
#include <string>

using namespace wordguess;
int fails = 0;
#define CHECK(cond, ...) do { if (!(cond)) { fails++; printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

// "C" right place, "P" elsewhere, "." not in the word.
std::string marks(const char* guess, const char* answer)
{
    Mark m[kLen];
    score(guess, answer, m);
    std::string s;
    for (int i = 0; i < kLen; i++) s += m[i] == Correct ? 'C' : m[i] == Present ? 'P' : '.';
    return s;
}

void expectMarks(const char* guess, const char* answer, const char* want)
{
    const std::string got = marks(guess, answer);
    CHECK(got == want, "%s vs %s: got %s want %s", guess, answer, got.c_str(), want);
}

// The words of one Python set literal in tools/gen_words5.py.
std::set<std::string> pySet(const std::string& src, const char* name)
{
    std::set<std::string> out;
    const std::string start = std::string(name) + " = set(\"\"\"";
    size_t a = src.find(start);
    if (a == std::string::npos) return out;
    a += start.size();
    const size_t b = src.find("\"\"\"", a);
    std::istringstream in(src.substr(a, b - a));
    std::string w;
    while (in >> w) out.insert(w);
    return out;
}

int main()
{
    // --- marking ---------------------------------------------------------------
    expectMarks("crane", "crane", "CCCCC");
    expectMarks("pious", "crane", ".....");
    expectMarks("nacre", "crane", "PPPPC");
    // A repeated guess letter when the answer has it once: one mark only,
    // the right-place one wins even when it comes later.
    expectMarks("geese", "these", "..CCC");
    expectMarks("eerie", "there", "P.P.C");
    expectMarks("speed", "abide", "..P.P");
    expectMarks("lolly", "hello", ".PCC.");
    expectMarks("hello", "lolly", "..CCP");
    expectMarks("eerie", "beret", "PCC..");
    // Answer has the letter twice, guess once: marked normally.
    expectMarks("cleat", "steel", ".PC.P");
    // Answer twice, guess twice in the wrong places: both present.
    expectMarks("eaten", "geese", "P..P.");
    // Guess three times, answer twice (one in place): the rest only once.
    expectMarks("eerie", "geese", "PC..C");
    expectMarks("sheep", "steep", "C.CCC");
    // Repeated letter, answer has it once.
    expectMarks("mamma", "crane", ".P...");
    expectMarks("aaaaa", "crane", "..C..");
    expectMarks("abbey", "babel", "PPCC.");
    expectMarks("ababa", "baaab", "PPCPP");

    // --- word lists ------------------------------------------------------------
    CHECK(answerCount() > 600, "answers: %d", answerCount());
    CHECK(guessCount() > answerCount() * 3, "guesses: %d", guessCount());
    {
        std::set<std::string> seen;
        for (int i = 0; i < answerCount(); i++) {
            const std::string w = answerAt(i);
            CHECK(seen.insert(w).second, "duplicate answer %s", w.c_str());
            CHECK(isWord(w), "answer %s is not a valid guess", w.c_str());
            CHECK(isAnswer(w), "isAnswer(%s)", w.c_str());
        }
        for (int i = 1; i < guessCount(); i++)
            CHECK(guessAt(i - 1) < guessAt(i), "guesses not sorted at %d", i);
        for (int i = 0; i < guessCount(); i++) CHECK(isWord(guessAt(i)), "lookup of %s", guessAt(i).c_str());
    }
    std::ifstream f("tools/gen_words5.py");
    CHECK(f.good(), "tools/gen_words5.py not found (run from the repo root)");
    const std::string src((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    const std::set<std::string> blocked = pySet(src, "BLOCK"), notAnswer = pySet(src, "NOT_ANSWER");
    CHECK(blocked.size() > 50, "blocklist read: %zu", blocked.size());
    for (const std::string& w : blocked) {
        CHECK(!isWord(w), "blocked word %s is a guess", w.c_str());
        CHECK(!isAnswer(w), "blocked word %s is an answer", w.c_str());
    }
    for (const std::string& w : notAnswer) CHECK(!isAnswer(w), "%s should not be an answer", w.c_str());
    for (const char* w : {"about", "crane", "house", "water", "their", "plant", "zebra"})
        CHECK(isWord(w), "%s should be a guess", w);
    for (const char* w : {"zzzzz", "abcde", "CRANE", "cran", "cranes", "", "cr ne"})
        CHECK(!isWord(w), "'%s' should not be a guess", w);

    // --- daily word ----------------------------------------------------------------
    CHECK(dayNumber(19700101) == 0, "epoch");
    CHECK(dayNumber(20261218) == 20805, "day number %ld", dayNumber(20261218));
    CHECK(dayNumber(20240301) - dayNumber(20240228) == 2, "leap day");
    CHECK(dailyWord(20261218) == dailyWord(20261218), "stable");
    CHECK(dailyIndex(20261218) == (int)(20805 % answerCount()), "index from the day number");
    {
        // Consecutive days differ, across month and year ends and a leap day,
        // and a whole cycle uses every answer once.
        const int days[] = {20261230, 20261231, 20270101, 20270102, 20280227, 20280228, 20280229, 20280301};
        for (size_t i = 1; i < sizeof days / sizeof days[0]; i++)
            CHECK(dailyWord(days[i - 1]) != dailyWord(days[i]), "%d and %d share a word", days[i - 1], days[i]);
        std::set<std::string> cycle;
        long d0 = dayNumber(20260101);
        for (long d = d0; d < d0 + answerCount(); d++) cycle.insert(answerAt((int)(d % answerCount())));
        CHECK((int)cycle.size() == answerCount(), "cycle covers %zu", cycle.size());
    }
    for (uint32_t s = 0; s < 200; s++) {
        const std::string w = practiceWord(s, "crane");
        CHECK(isAnswer(w) && w != "crane", "practice word %s", w.c_str());
    }

    // --- a game ---------------------------------------------------------------------
    {
        Game g;
        g.start("crane");
        CHECK(g.submit() == Game::TooShort, "empty submit");
        for (char c : std::string("ZZZZZ")) g.type(c);
        CHECK(g.typing == "zzzzz", "typed %s", g.typing.c_str());
        CHECK(!g.type('a'), "row full");
        CHECK(g.submit() == Game::NotWord && g.guesses.empty() && g.typing == "zzzzz", "not a word uses no try");
        for (int i = 0; i < 5; i++) g.erase();
        CHECK(!g.erase(), "nothing to erase");
        CHECK(!g.type('1') && !g.type(' '), "only letters");
        for (const char* w : {"pious", "nacre"}) {
            for (const char* c = w; *c; c++) g.type(*c);
            CHECK(g.submit() == Game::Added, "submit %s", w);
        }
        Mark lm[26];
        g.letterMarks(lm);
        CHECK(lm['p' - 'a'] == Absent && lm['n' - 'a'] == Present && lm['e' - 'a'] == Correct && lm['z' - 'a'] == Unknown,
              "keyboard marks");
        for (const char* c = "crane"; *c; c++) g.type(*c);
        CHECK(g.submit() == Game::Added && g.won() && g.over() && !g.lost(), "won");
        CHECK(!g.type('a') && g.submit() == Game::AlreadyOver, "over");
        Game h;
        h.start("crane");
        for (int r = 0; r < kRows; r++) { for (const char* c = "pious"; *c; c++) h.type(*c); h.submit(); }
        CHECK(h.lost() && h.over() && (int)h.guesses.size() == kRows, "lost after six");
    }

    // --- stats -----------------------------------------------------------------------
    {
        Stats s;
        s.record(true, 3, 20261216);
        s.record(true, 4, 20261217);
        CHECK(s.streak == 2 && s.best == 2 && s.played == 2 && s.wins == 2 && s.dist[2] == 1 && s.dist[3] == 1, "daily streak");
        s.record(true, 2, 20261217);
        CHECK(s.played == 2, "same day counted once");
        CHECK(s.currentStreak(20261218) == 2 && s.currentStreak(20261219) == 0, "streak breaks after a missed day");
        s.record(true, 5, 20261219);   // skipped the 18th
        CHECK(s.streak == 1 && s.best == 2, "skipped day restarts the streak");
        s.record(false, 6, 20261220);
        CHECK(s.streak == 0 && s.played == 4 && s.wins == 3 && s.winPercent() == 75, "loss");
        Stats p;
        p.record(true, 1); p.record(true, 6); p.record(false, 6); p.record(true, 2);
        CHECK(p.streak == 1 && p.best == 2 && p.dist[0] == 1 && p.dist[5] == 1 && p.winPercent() == 75, "practice");
    }

    // --- save file --------------------------------------------------------------------
    {
        Save a;
        a.mode = 1; a.highContrast = true; a.write = true;
        a.daily.start(dailyWord(20261218), 20261218);
        for (const char* w : {"pious", "nacre", "plant"}) { for (const char* c = w; *c; c++) a.daily.type(*c); a.daily.submit(); }
        a.daily.type('s'); a.daily.type('t');
        a.practice.start("zebra");
        a.dailyStats.record(true, 3, 20261217);
        a.practiceStats.record(true, 2); a.practiceStats.record(false, 6);
        const std::string text = toJson(a);
        Save b;
        CHECK(fromJson(text, b), "parse");
        CHECK(b.mode == 1 && b.highContrast && b.write, "flags");
        CHECK(b.daily.answer == a.daily.answer && b.daily.date == 20261218 && b.daily.guesses == a.daily.guesses &&
              b.daily.typing == "st", "daily game");
        CHECK(b.practice.answer == "zebra" && b.practice.guesses.empty() && b.practice.date == 0, "practice game");
        CHECK(b.dailyStats.played == 1 && b.dailyStats.streak == 1 && b.dailyStats.lastDate == 20261217 &&
              b.dailyStats.dist[2] == 1, "daily stats");
        CHECK(b.practiceStats.played == 2 && b.practiceStats.wins == 1 && b.practiceStats.best == 1 &&
              b.practiceStats.dist[1] == 1, "practice stats");
        CHECK(toJson(b) == text, "stable round trip");
        Save c;
        CHECK(!fromJson("not json", c) && !c.daily.active() && c.dailyStats.played == 0, "garbage");
        // Hand-edited nonsense is cleaned up, not trusted.
        CHECK(fromJson("{\"daily\":{\"answer\":\"zzzzz\"},\"practice\":{\"answer\":\"crane\",\"guesses\":"
                       "[\"crane\",\"pious\"],\"typing\":\"ab1cdefg\"},\"practiceStats\":{\"played\":2,\"wins\":9}}", c),
              "partial file");
        CHECK(!c.daily.active(), "bad answer dropped");
        CHECK(c.practice.guesses.size() == 1 && c.practice.won() && c.practice.typing.empty(), "nothing after a win");
        CHECK(c.practiceStats.wins == 2, "wins clamped to played");
    }

    // --- the Games hub's summary ---------------------------------------------------------
    {
        Save s;
        CHECK(hubSummary(s, 20261218).status == "New word today" && hubSummary(s, 20261218).lines.empty(), "hub: new");
        s.daily.start(dailyWord(20261218), 20261218);
        for (const char* w : {"pious", "nacre", "plant"}) { for (const char* c = w; *c; c++) s.daily.type(*c); s.daily.submit(); }
        s.dailyStats.record(true, 3, 20261217);
        s.practiceStats.record(true, 2); s.practiceStats.record(false, 6);
        games::Hub h = hubSummary(s, 20261218);
        CHECK(h.status == "Today's word: 3 tries left", "hub status: %s", h.status.c_str());
        CHECK(h.lines.size() == 4 && h.lines[0] == "Daily streak: 1 day" && h.lines[1] == "Best streak: 1 day" &&
              h.lines[2] == "Won 100% of 1 daily word" && h.lines[3] == "Practice: won 1 of 2", "hub lines");
        // The next day: a new word, the streak still alive; the day after, broken.
        CHECK(hubSummary(s, 20261219).status == "New word today", "hub: tomorrow");
        CHECK(hubSummary(s, 20261220).lines[0] == "Daily streak: 0 days", "hub: streak broken");
        for (char c : dailyWord(20261218)) s.daily.type(c);
        s.daily.submit();
        CHECK(hubSummary(s, 20261218).status == "Today's word solved in 4", "hub: solved");
        // Written into the save, which still reads back the same.
        const std::string text = toJson(s, hubJson(s, 20261218, 20261219));
        beam::mj::Value v;
        CHECK(beam::mj::parse(text, v) && v.get("hub") && v.get("hub")->str("status") == "Today's word solved in 4" &&
              v.get("hub")->num("date") == 20261218 && v.get("hub")->get("later") &&
              v.get("hub")->get("later")->str("status") == "New word today", "hub in save");
        Save t;
        CHECK(fromJson(text, t) && toJson(t) == toJson(s), "save with hub round trip");
    }

    if (fails) { printf("wordguess_test: %d failure(s)\n", fails); return 1; }
    printf("wordguess_test: all passed\n");
    return 0;
}
