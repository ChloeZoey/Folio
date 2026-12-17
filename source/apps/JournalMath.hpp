#pragma once
// Pure logic for the Journal (no 3DS APIs; unit-tested on the PC in
// tests/journal_test.cpp). Entries are keyed by packed yyyymmdd dates (see
// core/Date.hpp), one per day.

#include <string>
#include <vector>

namespace journalmath {

// Words: runs of characters other than spaces, tabs and newlines.
int wordCount(const std::string& text);

// The first line with something on it, trimmed; "" if the text is blank.
std::string firstLine(const std::string& text);

// True if the text has nothing but spaces, tabs and newlines.
bool blank(const std::string& text);

// Writing streaks over entry dates (any order). The current streak counts
// consecutive days ending today, or yesterday while today is still unwritten.
int currentStreak(const std::vector<int>& dates, int today);
int bestStreak(const std::vector<int>& dates);

// "On this day": entries on the same day of the month as `date` in earlier
// months, those from the same day in earlier years first, newest first
// within each group. Dates on or after `date` are ignored.
std::vector<int> onThisDay(const std::vector<int>& dates, int date);

// Whole months from `earlier` to `later` by calendar month (days ignored).
int monthsBetween(int earlier, int later);
// "1 month ago", "6 months ago", "1 year ago", "2 years, 3 months ago".
std::string agoText(int months);

} // namespace journalmath
