#include "core/Date.hpp"

#include <cstdio>
#include <cstdlib>

#include "core/Clock.hpp"

namespace date {

namespace {
const char* const kMonthsShort[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                    "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
const char* const kWeekdaysShort[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
bool g_dayFirst = false;
}

void setDayFirst(bool on) { g_dayFirst = on; }
bool dayFirst() { return g_dayFirst; }

std::string monthDay(int m, int d, bool fullMonth)
{
    const char* name = fullMonth ? rtc::monthName(((m - 1) % 12 + 12) % 12) : monthShort(m);
    char buf[32];
    if (g_dayFirst) snprintf(buf, sizeof buf, "%d %s", d, name);
    else snprintf(buf, sizeof buf, "%s %d", name, d);
    return buf;
}

std::string monthDayYear(int y, int m, int d, bool fullMonth)
{
    return monthDay(m, d, fullMonth) + (g_dayFirst ? " " : ", ") + std::to_string(y);
}

bool isLeap(int y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }

int daysInMonth(int y, int m)
{
    static const int kDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (m == 2 && isLeap(y)) return 29;
    return kDays[(m - 1 + 12) % 12];
}

// Howard Hinnant's days_from_civil.
long daysFromCivil(int y, int m, int d)
{
    y -= m <= 2;
    const long era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (long)doe - 719468;
}

int fromDays(long z)
{
    z += 719468;
    const long era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = (unsigned)(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    const int d = (int)(doy - (153 * mp + 2) / 5 + 1);
    const int m = (int)(mp < 10 ? mp + 3 : mp - 9);
    const int y = (int)(yoe + era * 400) + (m <= 2);
    return pack(y, m, d);
}

int weekday(int y, int m, int d)
{
    long z = daysFromCivil(y, m, d);
    return (int)((z % 7 + 11) % 7);   // 1970-01-01 was a Thursday
}

int today()
{
    LocalTime t = rtc::now();
    return pack(t.year, t.month + 1, t.day);
}

int addDays(int packed, int n)
{
    Ymd a = unpack(packed);
    return fromDays(daysFromCivil(a.y, a.m, a.d) + n);
}

int addMonths(int packed, int n)
{
    Ymd a = unpack(packed);
    int total = a.y * 12 + (a.m - 1) + n;
    int y = total / 12, m = total % 12 + 1;
    int d = a.d > daysInMonth(y, m) ? daysInMonth(y, m) : a.d;
    return pack(y, m, d);
}

long diffDays(int a, int b)
{
    Ymd x = unpack(a), y = unpack(b);
    return daysFromCivil(y.y, y.m, y.d) - daysFromCivil(x.y, x.m, x.d);
}

const char* monthShort(int m) { return kMonthsShort[((m - 1) % 12 + 12) % 12]; }
const char* weekdayShort(int wd) { return kWeekdaysShort[((wd % 7) + 7) % 7]; }

std::string formatShort(int packed)
{
    if (!packed) return "";
    Ymd a = unpack(packed);
    char buf[32];
    snprintf(buf, sizeof buf, "%s%s %s", weekdayShort(weekday(a.y, a.m, a.d)), g_dayFirst ? "" : ",",
             monthDay(a.m, a.d).c_str());
    return buf;
}

std::string formatLong(int packed)
{
    if (!packed) return "";
    Ymd a = unpack(packed);
    return monthDayYear(a.y, a.m, a.d, true);
}

std::string relative(int packed)
{
    if (!packed) return "";
    long n = diffDays(today(), packed);
    char buf[32];
    if (n == 0) return "Today";
    if (n == 1) return "Tomorrow";
    if (n == -1) return "Yesterday";
    if (n > 1 && n < 7) { snprintf(buf, sizeof buf, "In %ld days", n); return buf; }
    if (n < -1 && n > -7) { snprintf(buf, sizeof buf, "%ld days ago", -n); return buf; }
    return formatShort(packed);
}

} // namespace date
