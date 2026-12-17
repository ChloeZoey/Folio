#include "core/Clock.hpp"

#include <3ds.h>
#include <cstdio>
#include <ctime>

namespace {
// osGetTime() counts from 1900-01-01; Unix time counts from 1970-01-01.
constexpr u64 kSecondsFrom1900To1970 = 2208988800ULL;

const char* const kWeekdays[] = {
    "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday",
};
const char* const kMonths[] = {
    "January", "February", "March", "April", "May", "June",
    "July", "August", "September", "October", "November", "December",
};
} // namespace

namespace rtc {

u64 nowMs() { return osGetTime(); }

LocalTime now()
{
    u64 ms = osGetTime();
    // The console RTC holds local time, so gmtime() gives the local fields.
    time_t unixSeconds = (time_t)(ms / 1000 - kSecondsFrom1900To1970);
    struct tm tm;
    gmtime_r(&unixSeconds, &tm);

    LocalTime t;
    t.year    = tm.tm_year + 1900;
    t.month   = tm.tm_mon;
    t.day     = tm.tm_mday;
    t.weekday = tm.tm_wday;
    t.hour    = tm.tm_hour;
    t.minute  = tm.tm_min;
    t.second  = tm.tm_sec;
    t.millis  = (int)(ms % 1000);
    return t;
}

const char* weekdayName(int weekday) { return kWeekdays[((weekday % 7) + 7) % 7]; }
const char* monthName(int month) { return kMonths[((month % 12) + 12) % 12]; }

void formatTime(char* out, size_t n, const LocalTime& t, bool use24h, bool withSeconds)
{
    if (use24h) {
        if (withSeconds) snprintf(out, n, "%02d:%02d:%02d", t.hour, t.minute, t.second);
        else             snprintf(out, n, "%02d:%02d", t.hour, t.minute);
        return;
    }
    int h = t.hour % 12;
    if (h == 0) h = 12;
    const char* ampm = t.hour < 12 ? "AM" : "PM";
    if (withSeconds) snprintf(out, n, "%d:%02d:%02d %s", h, t.minute, t.second, ampm);
    else             snprintf(out, n, "%d:%02d %s", h, t.minute, ampm);
}

void formatLongDate(char* out, size_t n, const LocalTime& t)
{
    snprintf(out, n, "%s, %s %d", weekdayName(t.weekday), monthName(t.month), t.day);
}

} // namespace rtc
