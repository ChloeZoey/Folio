// Host-side unit tests for the Journal's pure logic. Run: tools/test.sh
#include "apps/JournalMath.hpp"
#include <cstdio>

int fails = 0;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

int main() {
    using namespace journalmath;

    // Word count
    CHECK(wordCount("") == 0);
    CHECK(wordCount("   \n\t ") == 0);
    CHECK(wordCount("Hello") == 1);
    CHECK(wordCount("  Went for a walk.\nSaw a heron!  ") == 7);
    CHECK(wordCount("caf\xC3\xA9 au lait") == 3);   // UTF-8 stays inside words

    // First line / blank
    CHECK(firstLine("") == "");
    CHECK(firstLine("\n\n  Rainy day  \nmore") == "Rainy day");
    CHECK(firstLine("One line") == "One line");
    CHECK(blank(" \n\t") && !blank(" a "));

    // Streaks (dates in any order, duplicates ignored)
    CHECK(currentStreak({}, 20261216) == 0);
    CHECK(currentStreak({20261216, 20261215, 20261214}, 20261216) == 3);
    CHECK(currentStreak({20261215, 20261214}, 20261216) == 2);          // today still unwritten
    CHECK(currentStreak({20261214, 20261213}, 20261216) == 0);          // missed yesterday
    CHECK(currentStreak({20261231, 20270101, 20270101}, 20270101) == 2); // across the year
    CHECK(bestStreak({20260101, 20260102, 20260103, 20260110, 20261216}) == 3);
    CHECK(bestStreak({}) == 0);

    // On this day: earlier years first, then earlier months, newest first
    std::vector<int> d = {20261216, 20251216, 20241216, 20261116, 20260616, 20261215, 20271216};
    std::vector<int> o = onThisDay(d, 20261216);
    CHECK(o.size() == 4);
    if (o.size() == 4) CHECK(o[0] == 20251216 && o[1] == 20241216 && o[2] == 20261116 && o[3] == 20260616);
    CHECK(onThisDay({20260131}, 20260228).empty());   // no fuzzy month ends
    CHECK(onThisDay({}, 20260228).empty());

    // Ago
    CHECK(monthsBetween(20251216, 20261216) == 12);
    CHECK(monthsBetween(20261130, 20261201) == 1);
    CHECK(agoText(1) == "1 month ago");
    CHECK(agoText(6) == "6 months ago");
    CHECK(agoText(12) == "1 year ago");
    CHECK(agoText(24) == "2 years ago");
    CHECK(agoText(15) == "1 year, 3 months ago");

    if (fails) { printf("journal_test: %d failure(s)\n", fails); return 1; }
    printf("journal_test: all passed\n");
    return 0;
}
