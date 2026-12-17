#include "apps/GlanceMath.hpp"

#include <algorithm>

#include "apps/TrackerMath.hpp"
#include "core/Date.hpp"

namespace glance {

std::string untilText(long long minutes)
{
    if (minutes <= 0) return "now";
    if (minutes < 60) return "in " + std::to_string(minutes) + " min";
    if (minutes < 48 * 60) {
        const long long h = minutes / 60, m = minutes % 60;
        if (m == 0 || h >= 10) return "in " + std::to_string(h) + " h";
        return "in " + std::to_string(h) + " h " + std::to_string(m) + " min";
    }
    return "in " + std::to_string(minutes / (24 * 60)) + " days";
}

std::vector<int> eventsAhead(const std::vector<Event>& today, int nowMin)
{
    std::vector<int> out;
    for (int i = 0; i < (int)today.size(); i++) {
        const Event& e = today[i];
        if (e.allDay || std::max(e.end, e.start + 1) > nowMin) out.push_back(i);
    }
    std::stable_sort(out.begin(), out.end(), [&](int a, int b) {
        const Event& x = today[a];
        const Event& y = today[b];
        if (x.allDay != y.allDay) return !x.allDay;
        return !x.allDay && x.start < y.start;
    });
    return out;
}

TodoSummary todoSummary(const std::vector<Task>& tasks, int today)
{
    TodoSummary s;
    for (int i = 0; i < (int)tasks.size(); i++) {
        const Task& t = tasks[i];
        if (t.done || !t.due || t.due > today) continue;
        if (t.due < today) s.overdue++;
        else s.dueToday++;
        if (s.top < 0) { s.top = i; continue; }
        const Task& b = tasks[s.top];
        if (t.due < b.due || (t.due == b.due && t.priority < b.priority)) s.top = i;
    }
    return s;
}

int nearestCountdown(const std::vector<Countdown>& all, int today, int nowMin, int withinDays, int* days)
{
    int best = -1;
    long bestDays = 0;
    int bestMin = 0;
    for (int i = 0; i < (int)all.size(); i++) {
        const Countdown& c = all[i];
        if (!c.date) continue;
        int when = c.yearly ? tracker::nextYearly(c.date, today) : c.date;
        const int at = c.hasTime ? c.time : 24 * 60;   // a date alone lasts all day
        if (when == today && at <= nowMin) {
            if (!c.yearly) continue;
            when = tracker::nextYearly(c.date, date::addDays(today, 1));
        }
        if (when < today) continue;
        const long d = date::diffDays(today, when);
        if (d > withinDays) continue;
        if (best < 0 || d < bestDays || (d == bestDays && at < bestMin)) {
            best = i;
            bestDays = d;
            bestMin = at;
        }
    }
    if (days) *days = (int)bestDays;
    return best;
}

HabitsToday habitsToday(const std::vector<Habit>& all, int today)
{
    HabitsToday h;
    const long day = tracker::dayNumber(today);
    for (int i = 0; i < (int)all.size(); i++) {
        if (all[i].perWeek != 0) continue;
        h.daily++;
        if (tracker::has(all[i].days, day)) h.done++;
        else if (h.next < 0) h.next = i;
    }
    return h;
}

std::vector<Row> choose(std::vector<Row> rows, int max)
{
    std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.priority < b.priority; });
    if ((int)rows.size() > max) rows.resize(std::max(0, max));
    return rows;
}

} // namespace glance
