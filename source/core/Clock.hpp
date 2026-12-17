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

// "9:41 PM" / "21:41" for a time of day given as hour (0-23) and minute.
void formatHM(char* out, size_t n, int hour, int minute, bool use24h);

// Durations: "1:02:03", "2:03", or with hundredths "2:03.45".
void formatDuration(char* out, size_t n, s64 ms, bool hundredths = false);

// Calendar math on console-clock milliseconds (local time since 1900).
constexpr s64 kMinuteMs = 60 * 1000LL;
constexpr s64 kHourMs = 60 * kMinuteMs;
constexpr s64 kDayMs = 24 * kHourMs;
inline s64 dayStart(s64 ms) { return ms - (ms % kDayMs); }
inline int weekdayOf(s64 ms) { return (int)((ms / kDayMs + 1) % 7); }   // 1900-01-01 was a Monday
LocalTime fromMs(s64 ms);

} // namespace rtc
