#pragma once
// Calendar dates (no time of day), stored compactly as yyyymmdd integers
// (0 = no date). Used for due dates, birthdays and calendar events.

#include <string>

namespace date {

struct Ymd { int y, m, d; };   // m: 1-12

inline int pack(int y, int m, int d) { return y * 10000 + m * 100 + d; }
inline Ymd unpack(int v) { return {v / 10000, v / 100 % 100, v % 100}; }

bool isLeap(int y);
int daysInMonth(int y, int m);
int weekday(int y, int m, int d);          // 0 = Sunday
long daysFromCivil(int y, int m, int d);   // days since 1970-01-01
int fromDays(long days);                   // packed date

int today();                                // packed, from the console clock
int addDays(int packed, int n);
int addMonths(int packed, int n);          // clamps the day (Jan 31 + 1 = Feb 28)
long diffDays(int a, int b);               // b - a, in days

const char* monthShort(int m);             // "Dec"
const char* weekdayShort(int wd);          // "Wed"

std::string formatShort(int packed);       // "Wed, Dec 16"
std::string formatLong(int packed);        // "December 16, 2026"
std::string relative(int packed);          // "Today", "Tomorrow", "In 3 days", "2 days ago", "Mon, Dec 21"

} // namespace date
