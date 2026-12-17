#pragma once
// Wall-clock helpers built on the console RTC (osGetTime).
// Everything time-related goes through here so that timers and alarms
// stay correct across sleep mode (the RTC keeps running while asleep).

#include <3ds/types.h>
#include <cstddef>

struct LocalTime {
    int year;      // e.g. 2026
    int month;     // 0-11
    int day;       // 1-31
    int weekday;   // 0 = Sunday
    int hour;      // 0-23
    int minute;
    int second;
    int millis;
};

namespace rtc {

// Milliseconds on the console clock. Monotonic enough for UI timing.
u64 nowMs();

LocalTime now();

const char* weekdayName(int weekday);   // "Wednesday"
const char* monthName(int month);       // "December"

// "9:41 PM" / "21:41" (optionally with seconds).
void formatTime(char* out, size_t n, const LocalTime& t, bool use24h, bool withSeconds = false);

// "Wednesday, December 16"
void formatLongDate(char* out, size_t n, const LocalTime& t);

} // namespace rtc
