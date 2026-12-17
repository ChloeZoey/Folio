// Host-side unit tests for the home screen summary's pure logic. Run: tools/test.sh
#include "apps/GlanceMath.hpp"
#include <cstdio>

int fails = 0;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static Event ev(const char* title, bool allDay, int start, int end)
{
    Event e;
    e.title = title; e.allDay = allDay; e.start = start; e.end = end;
    return e;
}

static Task task(int due, int priority, bool done = false)
{
    Task t;
    t.due = due; t.priority = priority; t.done = done;
    return t;
}

static Countdown cd(int date, bool yearly, bool hasTime = false, int time = 0)
{
    Countdown c;
    c.date = date; c.yearly = yearly; c.hasTime = hasTime; c.time = time;
    return c;
}

int main() {
    using namespace glance;

    // Time until
    CHECK(untilText(-3) == "now");
    CHECK(untilText(0) == "now");
    CHECK(untilText(1) == "in 1 min");
    CHECK(untilText(59) == "in 59 min");
    CHECK(untilText(60) == "in 1 h");
    CHECK(untilText(65) == "in 1 h 5 min");
    CHECK(untilText(9 * 60 + 59) == "in 9 h 59 min");
    CHECK(untilText(13 * 60 + 20) == "in 13 h");
    CHECK(untilText(47 * 60) == "in 47 h");
    CHECK(untilText(3 * 24 * 60 + 5) == "in 3 days");

    // Events: over ones dropped, under-way first, all-day last
    std::vector<Event> day = {ev("Lunch", false, 12 * 60, 13 * 60), ev("Holiday", true, 0, 0),
                              ev("Standup", false, 9 * 60, 9 * 60 + 15), ev("Yoga", false, 18 * 60, 19 * 60)};
    std::vector<int> a = eventsAhead(day, 12 * 60 + 30);
    CHECK(a.size() == 3);
    if (a.size() == 3) CHECK(a[0] == 0 && a[1] == 3 && a[2] == 1);
    a = eventsAhead(day, 8 * 60);
    CHECK(a.size() == 4 && a[0] == 2);
    a = eventsAhead(day, 23 * 60 + 59);
    CHECK(a.size() == 1 && a[0] == 1);   // the all-day event lasts all day
    CHECK(eventsAhead({ev("Zero", false, 600, 600)}, 600).empty() == false);   // no length: until its minute ends
    CHECK(eventsAhead({ev("Zero", false, 600, 600)}, 601).empty());
    CHECK(eventsAhead({}, 0).empty());

    // To-dos due today and overdue
    const int today = 20261217;
    std::vector<Task> ts = {task(today, 3), task(20261216, 4), task(today, 1), task(20261210, 2, true),
                            task(20261218, 1), task(0, 1), task(20261215, 4)};
    TodoSummary s = todoSummary(ts, today);
    CHECK(s.dueToday == 2 && s.overdue == 2);
    CHECK(s.top == 6);   // the oldest due date wins over priority
    ts = {task(today, 3), task(today, 1), task(today, 1)};
    s = todoSummary(ts, today);
    CHECK(s.dueToday == 3 && s.overdue == 0 && s.top == 1);   // then priority, first one on ties
    s = todoSummary({task(20261218, 1), task(0, 1), task(today, 1, true)}, today);
    CHECK(s.dueToday == 0 && s.overdue == 0 && s.top == -1);

    // Countdowns
    int days = -1;
    std::vector<Countdown> cs = {cd(20261225, false), cd(19681219, true), cd(20261201, false), cd(20270301, false)};
    CHECK(nearestCountdown(cs, today, 600, 30, &days) == 1 && days == 2);   // yearly birthday rolls to this year
    CHECK(nearestCountdown(cs, today, 600, 1, &days) == -1);                // none within a day
    cs = {cd(today, false, true, 20 * 60), cd(20261218, false)};
    CHECK(nearestCountdown(cs, today, 19 * 60, 7, &days) == 0 && days == 0);
    CHECK(nearestCountdown(cs, today, 20 * 60, 7, &days) == 1 && days == 1);   // tonight's has started
    cs = {cd(19901217, true, true, 9 * 60)};
    CHECK(nearestCountdown(cs, today, 10 * 60, 400, &days) == 0 && days == 365);   // next year's
    cs = {cd(today, false), cd(today, false, true, 8 * 60)};
    CHECK(nearestCountdown(cs, today, 7 * 60, 7, &days) == 1 && days == 0);   // the earlier one today
    CHECK(nearestCountdown({}, today, 0, 7, &days) == -1);

    // Habits ticked today (daily ones only)
    Habit h1, h2, h3, h4;
    const long t = 20804;   // 2026-12-17 as a day number
    h1.days = {t - 1, t}; h2.days = {t - 1}; h3.perWeek = 3; h3.days = {t}; h4.days = {};
    HabitsToday ht = habitsToday({h1, h2, h3, h4}, today);
    CHECK(ht.daily == 3 && ht.done == 1 && ht.next == 1);
    ht = habitsToday({h1}, today);
    CHECK(ht.daily == 1 && ht.done == 1 && ht.next == -1);
    CHECK(habitsToday({h3}, today).daily == 0);

    // Choosing rows: priority order, stable, capped
    std::vector<Row> rows(4);
    rows[0].priority = 5; rows[0].text = "a";
    rows[1].priority = 1; rows[1].text = "b";
    rows[2].priority = 5; rows[2].text = "c";
    rows[3].priority = 3; rows[3].text = "d";
    std::vector<Row> c = choose(rows, 3);
    CHECK(c.size() == 3);
    if (c.size() == 3) CHECK(c[0].text == "b" && c[1].text == "d" && c[2].text == "a");
    CHECK(choose(rows, 10).size() == 4);
    CHECK(choose(rows, 0).empty());

    if (fails) { printf("glance_test: %d failure(s)\n", fails); return 1; }
    printf("glance_test: all passed\n");
    return 0;
}
