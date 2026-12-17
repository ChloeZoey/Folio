#pragma once
// Pure date math for Countdowns and Habits (no 3DS APIs; unit-tested on the
// PC in tests/tracker_test.cpp).
//
// Dates are packed yyyymmdd (see core/Date.hpp). Habit completions are day
// numbers: days since 1970-01-01 (date::daysFromCivil), kept sorted.

#include <string>
#include <vector>

namespace tracker {

// ------------------------------------------------------------ countdowns
// The yearly occurrence of `packed` on or after `today` (Feb 29 falls on
// Feb 28 in other years). Dates before the first occurrence aren't special:
// a birthday in the future simply counts down to that day.
int nextYearly(int packed, int today);

// Minutes from (fromDate, fromMin) to (toDate, toMin); negative if past.
long long minutesBetween(int fromDate, int fromMin, int toDate, int toMin);

// Whole calendar years, months and days from a to b (a <= b; swapped if not).
struct Span { int years, months, days; };
Span calendarSpan(int a, int b);

// "1st", "2nd", "3rd", "11th", "22nd"...
std::string ordinal(int n);

// ---------------------------------------------------------------- habits
long dayNumber(int packed);          // packed date -> day number
int fromDayNumber(long day);         // day number -> packed date
int weekdayOfDay(long day);          // 0 = Sunday
long weekStart(long day);            // the Sunday on or before `day`

bool has(const std::vector<long>& days, long day);
void toggle(std::vector<long>& days, long day);   // keeps the list sorted
// Completions in [from, to] (inclusive).
int countIn(const std::vector<long>& days, long from, long to);

// perWeek: 0 = daily (streaks in days), 1-6 = N times a week (in weeks).
// A streak isn't broken by today (or this week) being still unfinished.
int currentStreak(const std::vector<long>& days, int perWeek, long today);
int bestStreak(const std::vector<long>& days, int perWeek);
// How well the target was met over the last `window` days (fewer if the
// habit is newer: it starts at `created` or the first completion), 0-100.
int completionPercent(const std::vector<long>& days, int perWeek, long created, long today, int window = 30);

// Compact text form for habits.json: runs of consecutive days, e.g.
// "20790-20795,20800". unpackDays sorts, drops duplicates and ignores junk.
std::string packDays(const std::vector<long>& days);
std::vector<long> unpackDays(const std::string& s);

} // namespace tracker
