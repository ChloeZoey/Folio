// Host-side unit tests for Countdowns / Habits date math. Run: tools/test.sh
#include "apps/TrackerMath.hpp"
#include "core/Date.hpp"
#include <cstdio>

int fails = 0;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

int main() {
    using namespace tracker;

    // Yearly roll-over
    CHECK(nextYearly(19900520, 20261216) == 20270520);
    CHECK(nextYearly(19901220, 20261216) == 20261220);
    CHECK(nextYearly(19901216, 20261216) == 20261216);   // today stays today
    CHECK(nextYearly(19901215, 20261216) == 20271215);
    CHECK(nextYearly(20000229, 20260101) == 20260228);   // leap day in a common year
    CHECK(nextYearly(20000229, 20280101) == 20280229);
    CHECK(nextYearly(20000229, 20270301) == 20280229);
    CHECK(nextYearly(20300101, 20261216) == 20270101);   // only month/day matter

    // Minutes
    CHECK(minutesBetween(20261216, 600, 20261216, 630) == 30);
    CHECK(minutesBetween(20261216, 23 * 60, 20261217, 60) == 120);
    CHECK(minutesBetween(20261217, 0, 20261216, 0) == -1440);
    CHECK(minutesBetween(20261231, 0, 20270101, 0) == 1440);

    // Calendar spans
    Span s = calendarSpan(20261216, 20270109);
    CHECK(s.years == 0 && s.months == 0 && s.days == 24);
    s = calendarSpan(20261216, 20280217);
    CHECK(s.years == 1 && s.months == 2 && s.days == 1);
    s = calendarSpan(20260131, 20260228);   // Jan 31 + 1 month clamps to Feb 28
    CHECK(s.years == 0 && s.months == 1 && s.days == 0);
    s = calendarSpan(20270109, 20261216);   // order doesn't matter
    CHECK(s.months == 0 && s.days == 24);
    s = calendarSpan(20261216, 20261216);
    CHECK(s.years == 0 && s.months == 0 && s.days == 0);

    CHECK(ordinal(1) == "1st" && ordinal(2) == "2nd" && ordinal(3) == "3rd" && ordinal(4) == "4th");
    CHECK(ordinal(11) == "11th" && ordinal(12) == "12th" && ordinal(13) == "13th");
    CHECK(ordinal(21) == "21st" && ordinal(102) == "102nd" && ordinal(111) == "111th");

    // Day numbers and weeks
    const long t = dayNumber(20261216);   // a Wednesday
    CHECK(fromDayNumber(t) == 20261216);
    CHECK(dayNumber(19700101) == 0);
    CHECK(weekdayOfDay(t) == 3);
    CHECK(weekdayOfDay(0) == 4);
    CHECK(weekdayOfDay(-1) == 3);
    CHECK(weekStart(t) == dayNumber(20261213));
    CHECK(weekStart(dayNumber(20261213)) == dayNumber(20261213));

    // Sorted toggling
    std::vector<long> d;
    toggle(d, t); toggle(d, t - 2); toggle(d, t - 1);
    CHECK(d.size() == 3 && d[0] == t - 2 && d[2] == t);
    toggle(d, t - 1);
    CHECK(d.size() == 2 && !has(d, t - 1) && has(d, t));
    CHECK(countIn(d, t - 5, t) == 2 && countIn(d, t, t - 1) == 0);

    // Daily streaks
    d = {t - 6, t - 5, t - 3, t - 2, t - 1};
    CHECK(currentStreak(d, 0, t) == 3);       // today still open: streak lives
    d.push_back(t);
    CHECK(currentStreak(d, 0, t) == 4);
    CHECK(currentStreak(d, 0, t + 2) == 0);   // missed a day
    CHECK(bestStreak(d, 0) == 4);
    CHECK(bestStreak({}, 0) == 0);
    CHECK(currentStreak({}, 0, t) == 0);

    // Weekly streaks: 2 a week. Weeks start Sunday Dec 13 (t-3).
    const long w0 = weekStart(t);
    d = {w0 - 14, w0 - 12, w0 - 7, w0 - 3, w0 + 1};   // two weeks ago: 2, last week: 2, this week: 1
    CHECK(currentStreak(d, 2, t) == 2);       // this week unfinished
    toggle(d, w0 + 2);
    CHECK(currentStreak(d, 2, t) == 3);
    CHECK(bestStreak(d, 2) == 3);
    CHECK(currentStreak(d, 2, t + 14) == 0);
    d = {w0 - 21, w0 - 20, w0 - 7, w0};        // a gap week
    CHECK(bestStreak(d, 2) == 1);

    // Completion %
    d = {};
    for (int i = 28; i >= 0; i -= 2) d.push_back(t - i);   // every other day: 15 of 30 (sorted)
    CHECK(completionPercent(d, 0, t - 100, t) == 50);
    CHECK(completionPercent({t - 2, t}, 0, t - 3, t) == 50);   // newer habit: 2 of 4 days
    CHECK(completionPercent(d, 0, t - 3, t) == 52);          // earlier completions count: 15 of 29
    CHECK(completionPercent({t}, 0, t, t) == 100);
    CHECK(completionPercent({t - 1}, 0, t, t) == 50);       // logged yesterday when created today
    CHECK(completionPercent({}, 0, t, t) == 0);
    CHECK(completionPercent(d, 3, t - 100, t) == 100);       // 15 done vs ~12.9 expected
    CHECK(completionPercent({t - 1, t - 8}, 3, t - 100, t) == 16);   // 2 of 12.9

    // Compact storage
    CHECK(packDays({}) == "");
    CHECK(packDays({5}) == "5");
    CHECK(packDays({20790, 20791, 20792, 20795, 20797, 20798}) == "20790-20792,20795,20797-20798");
    CHECK(unpackDays("20790-20792,20795,20797-20798") == std::vector<long>({20790, 20791, 20792, 20795, 20797, 20798}));
    CHECK(unpackDays("9,3,3-4, x7") == std::vector<long>({3, 4, 7, 9}));
    CHECK(unpackDays("") .empty());
    CHECK(unpackDays("10-5") == std::vector<long>({10}));
    for (const auto& v : {std::vector<long>{1, 2, 3, 10, 12, 13, 100}, std::vector<long>{20000}})
        CHECK(unpackDays(packDays(v)) == v);

    printf(fails ? "tracker: %d FAILED\n" : "tracker: all passed\n", fails);
    return fails != 0;
}
