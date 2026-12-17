#include "apps/TrackerMath.hpp"

#include <algorithm>
#include <cstdlib>

#include "core/Date.hpp"

namespace tracker {

int nextYearly(int packed, int today)
{
    const date::Ymd a = date::unpack(packed), t = date::unpack(today);
    auto inYear = [&](int y) {
        const int d = std::min(a.d, date::daysInMonth(y, a.m));
        return date::pack(y, a.m, d);
    };
    const int thisYear = inYear(t.y);
    return thisYear >= today ? thisYear : inYear(t.y + 1);
}

long long minutesBetween(int fromDate, int fromMin, int toDate, int toMin)
{
    return (long long)date::diffDays(fromDate, toDate) * 1440 + toMin - fromMin;
}

Span calendarSpan(int a, int b)
{
    if (a > b) std::swap(a, b);
    int months = 0;
    // addMonths clamps the day, so step from `a` each time (not cumulatively).
    while (date::addMonths(a, months + 1) <= b) months++;
    const int days = (int)date::diffDays(date::addMonths(a, months), b);
    return {months / 12, months % 12, days};
}

std::string ordinal(int n)
{
    const int t = n % 100;
    const char* suffix = "th";
    if (t < 11 || t > 13) {
        if (n % 10 == 1) suffix = "st";
        else if (n % 10 == 2) suffix = "nd";
        else if (n % 10 == 3) suffix = "rd";
    }
    return std::to_string(n) + suffix;
}

long dayNumber(int packed)
{
    const date::Ymd a = date::unpack(packed);
    return date::daysFromCivil(a.y, a.m, a.d);
}

int fromDayNumber(long day) { return date::fromDays(day); }

int weekdayOfDay(long day) { return (int)(((day % 7) + 11) % 7); }   // 1970-01-01 was a Thursday

long weekStart(long day) { return day - weekdayOfDay(day); }

bool has(const std::vector<long>& days, long day)
{
    return std::binary_search(days.begin(), days.end(), day);
}

void toggle(std::vector<long>& days, long day)
{
    auto it = std::lower_bound(days.begin(), days.end(), day);
    if (it != days.end() && *it == day) days.erase(it);
    else days.insert(it, day);
}

int countIn(const std::vector<long>& days, long from, long to)
{
    if (to < from) return 0;
    return (int)(std::upper_bound(days.begin(), days.end(), to) - std::lower_bound(days.begin(), days.end(), from));
}

int currentStreak(const std::vector<long>& days, int perWeek, long today)
{
    int streak = 0;
    if (perWeek <= 0) {
        long d = has(days, today) ? today : today - 1;
        while (has(days, d)) { streak++; d--; }
        return streak;
    }
    long w = weekStart(today);
    if (countIn(days, w, w + 6) >= perWeek) streak++;
    for (w -= 7; countIn(days, w, w + 6) >= perWeek; w -= 7) streak++;
    return streak;
}

int bestStreak(const std::vector<long>& days, int perWeek)
{
    if (days.empty()) return 0;
    int best = 0, run = 0;
    if (perWeek <= 0) {
        for (size_t i = 0; i < days.size(); i++) {
            run = (i > 0 && days[i] == days[i - 1] + 1) ? run + 1 : 1;
            best = std::max(best, run);
        }
        return best;
    }
    for (long w = weekStart(days.front()); w <= days.back(); w += 7) {
        run = countIn(days, w, w + 6) >= perWeek ? run + 1 : 0;
        best = std::max(best, run);
    }
    return best;
}

int completionPercent(const std::vector<long>& days, int perWeek, long created, long today, int window)
{
    long start = std::max(created, today - window + 1);
    if (!days.empty() && days.front() < start && days.front() > today - window) start = days.front();
    const long n = today - start + 1;
    if (n <= 0) return 0;
    const int done = countIn(days, start, today);
    double pct;
    if (perWeek <= 0) pct = 100.0 * done / n;
    else pct = 100.0 * done / std::max(1.0, perWeek * n / 7.0);
    return std::clamp((int)(pct + 0.5), 0, 100);
}

std::string packDays(const std::vector<long>& days)
{
    std::string out;
    for (size_t i = 0; i < days.size();) {
        size_t j = i;
        while (j + 1 < days.size() && days[j + 1] == days[j] + 1) j++;
        if (!out.empty()) out += ',';
        out += std::to_string(days[i]);
        if (j > i) out += '-' + std::to_string(days[j]);
        i = j + 1;
    }
    return out;
}

std::vector<long> unpackDays(const std::string& s)
{
    std::vector<long> out;
    const char* p = s.c_str();
    while (*p) {
        char* end;
        long a = strtol(p, &end, 10);
        if (end == p) { p++; continue; }   // skip junk
        long b = a;
        p = end;
        if (*p == '-' && p[1] >= '0' && p[1] <= '9') {
            b = strtol(p + 1, &end, 10);
            p = end;
        }
        if (b < a || b - a > 100000) b = a;   // nonsense range: keep its start
        for (long d = a; d <= b; d++) out.push_back(d);
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

} // namespace tracker
