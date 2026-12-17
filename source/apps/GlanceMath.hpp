#pragma once
// Pure logic behind the home screen's "today at a glance" summary (no 3DS
// APIs; unit-tested on the PC in tests/glance_test.cpp). scenes/Glance
// gathers the data from the stores and draws the rows.
//
// Dates are packed yyyymmdd (core/Date.hpp); times of day are minutes after
// midnight.
#include <string>
#include <vector>

#include "apps/DataStores.hpp"

namespace glance {

// How long until something: "now", "in 5 min", "in 1 h 5 min", "in 13 h",
// "in 2 days". Minutes are dropped from 10 hours on; negative reads "now".
std::string untilText(long long minutes);

// Of the events happening today (already filtered by the caller with
// events::occursOn), those not over yet at `nowMin`, in the order to show:
// timed events by start time (one under way first), then all-day events.
// Returns indices into `today`.
std::vector<int> eventsAhead(const std::vector<Event>& today, int nowMin);

// Open to-dos due today or earlier.
struct TodoSummary {
    int dueToday = 0;
    int overdue = 0;
    int top = -1;   // the one to name: oldest due date, then highest priority; -1 if none
};
TodoSummary todoSummary(const std::vector<Task>& tasks, int today);

// The soonest countdown still ahead (today counts until its time has passed,
// for one with a time), within `withinDays` days. Yearly ones roll over.
// Returns its index or -1; *days gets the days until it (0 = today).
int nearestCountdown(const std::vector<Countdown>& all, int today, int nowMin, int withinDays, int* days);

// Daily habits (perWeek 0) and how many of them are ticked today; `next` is
// the first one (in the user's order) still to do, or -1.
struct HabitsToday {
    int daily = 0;
    int done = 0;
    int next = -1;
};
HabitsToday habitsToday(const std::vector<Habit>& all, int today);

// A row of the summary. Lower priority numbers are more important; rows are
// kept in priority order and the least important dropped when out of room.
struct Row {
    int priority = 0;
    std::string lead;       // drawn before the text in the accent colour (a time)
    std::string text;
    std::string detail;     // right-aligned, softer
    bool warn = false;      // detail in the warning colour (overdue, over budget)
    int icon = 0;           // which app it is about (scenes/Glance decides)
    int live = 0;           // scenes/Glance: text redrawn every frame (running timers); 0 = static
};
std::vector<Row> choose(std::vector<Row> rows, int max);

} // namespace glance
