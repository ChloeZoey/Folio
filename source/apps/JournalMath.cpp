#include "apps/JournalMath.hpp"

#include <algorithm>

#include "apps/TrackerMath.hpp"
#include "core/Date.hpp"

namespace journalmath {

namespace {
bool space(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }

std::vector<long> dayNumbers(const std::vector<int>& dates)
{
    std::vector<long> days;
    days.reserve(dates.size());
    for (int d : dates)
        if (d > 0) days.push_back(tracker::dayNumber(d));
    std::sort(days.begin(), days.end());
    days.erase(std::unique(days.begin(), days.end()), days.end());
    return days;
}
} // namespace

int wordCount(const std::string& text)
{
    int n = 0;
    bool inWord = false;
    for (char c : text) {
        if (space(c)) inWord = false;
        else if (!inWord) { inWord = true; n++; }
    }
    return n;
}

std::string firstLine(const std::string& text)
{
    size_t start = 0;
    while (start < text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        size_t a = start, b = end;
        while (a < b && space(text[a])) a++;
        while (b > a && space(text[b - 1])) b--;
        if (a < b) return text.substr(a, b - a);
        start = end + 1;
    }
    return "";
}

bool blank(const std::string& text)
{
    for (char c : text)
        if (!space(c)) return false;
    return true;
}

int currentStreak(const std::vector<int>& dates, int today)
{
    return tracker::currentStreak(dayNumbers(dates), 0, tracker::dayNumber(today));
}

int bestStreak(const std::vector<int>& dates)
{
    return tracker::bestStreak(dayNumbers(dates), 0);
}

int monthsBetween(int earlier, int later)
{
    const date::Ymd a = date::unpack(earlier), b = date::unpack(later);
    return (b.y * 12 + b.m) - (a.y * 12 + a.m);
}

std::vector<int> onThisDay(const std::vector<int>& dates, int date)
{
    const date::Ymd t = date::unpack(date);
    std::vector<int> years, months;
    for (int d : dates) {
        if (d <= 0 || d >= date) continue;
        const date::Ymd e = date::unpack(d);
        if (e.d != t.d) continue;
        (e.m == t.m ? years : months).push_back(d);
    }
    std::sort(years.rbegin(), years.rend());
    std::sort(months.rbegin(), months.rend());
    years.erase(std::unique(years.begin(), years.end()), years.end());
    months.erase(std::unique(months.begin(), months.end()), months.end());
    years.insert(years.end(), months.begin(), months.end());
    return years;
}

std::string agoText(int months)
{
    if (months <= 0) return "This month";
    const int y = months / 12, m = months % 12;
    auto part = [](int n, const char* one, const char* many) { return std::to_string(n) + " " + (n == 1 ? one : many); };
    if (!y) return part(m, "month", "months") + " ago";
    if (!m) return part(y, "year", "years") + " ago";
    return part(y, "year", "years") + ", " + part(m, "month", "months") + " ago";
}

} // namespace journalmath
