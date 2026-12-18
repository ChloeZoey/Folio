#include "scenes/Glance.hpp"

#include <algorithm>
#include <cstdio>

#include "apps/AppRegistry.hpp"
#include "apps/DataStores.hpp"
#include "apps/ExpenseStore.hpp"
#include "apps/JournalMath.hpp"
#include "apps/JournalStore.hpp"
#include "apps/Services.hpp"
#include "core/Clock.hpp"
#include "core/Crypto.hpp"
#include "core/Date.hpp"
#include "core/DebugOpen.hpp"
#include "core/Lock.hpp"
#include "core/Settings.hpp"
#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"
#include "ui/Widgets.hpp"

using namespace theme;

namespace {

// What a row is about: its icon, and the order rows are listed in.
enum Kind { Focus, Timer, AlarmK, EventK, TodoK, BudgetK, HabitK, CountdownK, JournalK, kKinds };

const char* const kKindApp[kKinds] = {"Timer", "Timer", "Clock", "Calendar", "To-Do", "Expenses", "Habits", "Countdowns", "Journal"};

// Live rows (redrawn every frame).
enum Live { NotLive, LiveFocus, LiveTimer };

std::string hm(int minutes)
{
    char buf[16];
    rtc::formatHM(buf, sizeof buf, minutes / 60 % 24, minutes % 60, settings().use24h);
    return buf;
}

glance::Row row(Kind k, int priority)
{
    glance::Row r;
    r.icon = k;
    r.priority = priority;
    return r;
}

// Fits s into maxW at `scale` with the glyph table (no text buffer), adding
// an ellipsis when it has to cut.
std::string fitText(Gfx& g, const std::string& s, float maxW, float scale)
{
    if (maxW <= 0) return "";
    if (g.measure(s, 0, s.size(), scale) <= maxW) return s;
    const std::string ell = "\xE2\x80\xA6";
    const float ew = g.measure(ell, 0, ell.size(), scale);
    size_t n = s.size();
    while (n > 0) {
        do n--; while (n > 0 && ((unsigned char)s[n] & 0xC0) == 0x80);
        size_t m = n;
        while (m > 0 && s[m - 1] == ' ') m--;
        if (g.measure(s, 0, m, scale) + ew <= maxW) return s.substr(0, m) + ell;
    }
    return ell;
}

constexpr float kTextScale = 0.5f, kDetailScale = 0.45f;
constexpr float kIcon = 18, kTextX = 26;   // icon size, text start (from the row's x)

} // namespace

void Glance::update()
{
    frames_++;
    const LocalTime now = rtc::now();
    const int key = now.day * 1440 + now.hour * 60 + now.minute;
    if (key != minuteKey_) { minuteKey_ = key; dirty_ = true; }
    // Encrypted data that's still locked can't be read (and reading it would
    // leave the stores refusing to save): leave it out until it's unlocked.
    const bool ok = !settings().encryptData || crypto::hasDataKey();
    if (ok != privateOk_) { privateOk_ = ok; dirty_ = true; }
    if (frames_ < 2) return;   // the first frame goes up before any store is read
    if (stage_ == 0 && dirty_) {
        dirty_ = false;
        pending_.clear();
        stage_ = 1;
    }
    if (stage_ > 0) step();
}

// One store per call; the finished rows go live together.
void Glance::step()
{
    const int today = date::today();
    const LocalTime lt = rtc::now();
    const int nowMin = lt.hour * 60 + lt.minute;
    const s64 nowMs = (s64)rtc::nowMs();
    const bool priv = privateOk_;

    switch (stage_++) {
    case 1: {   // background services: always in memory
        if (services::pomodoroActive()) {
            glance::Row r = row(Focus, 1);
            r.live = LiveFocus;
            pending_.push_back(r);
        }
        if (services::soonestTimer(nowMs)) {
            glance::Row r = row(Timer, 1);
            r.live = LiveTimer;
            pending_.push_back(r);
        }
        s64 when = 0;
        if (const Alarm* a = services::nextAlarm(nowMs, &when)) {
            const long long mins = (when - nowMs + rtc::kMinuteMs - 1) / rtc::kMinuteMs;
            if (mins <= 24 * 60) {
                glance::Row r = row(AlarmK, 2);
                const LocalTime at = rtc::fromMs(when);
                r.lead = hm(at.hour * 60 + at.minute);
                r.text = a->label.empty() ? (a->snoozeUntil ? "Snoozed alarm" : "Alarm") : a->label;
                r.detail = glance::untilText(mins);
                pending_.push_back(r);
            }
        }
        break;
    }
    case 2: {   // calendar
        if (!priv) break;
        std::vector<Event> day;
        for (const Event& e : events::all())
            if (events::occursOn(e, today)) day.push_back(e);
        std::vector<int> ahead = glance::eventsAhead(day, nowMin);
        for (int i = 0; i < (int)ahead.size() && i < 2; i++) {
            const Event& e = day[ahead[i]];
            glance::Row r = row(EventK, i == 0 ? 3 : 5);
            r.lead = e.allDay ? "Today" : hm(e.start);
            r.text = e.title.empty() ? "Event" : e.title;
            if (!e.allDay) r.detail = e.start <= nowMin ? "now" : glance::untilText(e.start - nowMin);
            const int more = (int)ahead.size() - i - 1;
            if (i == 1 && more > 0) r.detail = "+" + std::to_string(more) + " more";
            pending_.push_back(r);
        }
        if (ahead.empty()) {   // nothing left today: tomorrow's first
            const int tomorrow = date::addDays(today, 1);
            day.clear();
            for (const Event& e : events::all())
                if (events::occursOn(e, tomorrow)) day.push_back(e);
            ahead = glance::eventsAhead(day, -1);
            if (!ahead.empty()) {
                const Event& e = day[ahead[0]];
                glance::Row r = row(EventK, 5);
                r.lead = e.allDay ? "Tomorrow" : hm(e.start);
                r.text = e.title.empty() ? "Event" : e.title;
                r.detail = e.allDay ? "" : "tomorrow";
                pending_.push_back(r);
            }
        }
        break;
    }
    case 3: {   // to-dos
        if (!priv) break;
        const std::vector<Task>& tasks = todos::all();
        const glance::TodoSummary s = glance::todoSummary(tasks, today);
        if (s.top < 0) break;
        glance::Row r = row(TodoK, 4);
        r.text = tasks[s.top].title.empty() ? "To-do" : tasks[s.top].title;
        char buf[48];
        if (s.overdue && s.dueToday) snprintf(buf, sizeof buf, "%d overdue, %d today", s.overdue, s.dueToday);
        else if (s.overdue) snprintf(buf, sizeof buf, "%d overdue", s.overdue);
        else snprintf(buf, sizeof buf, "%d due today", s.dueToday);
        r.detail = buf;
        r.warn = s.overdue > 0;
        pending_.push_back(r);
        break;
    }
    case 4: {   // budget
        if (!priv || expenses::isProtected()) break;   // its own password: never on the home screen
        const long long budget = expenses::budget();
        if (budget <= 0) break;
        const date::Ymd d = date::unpack(today);
        const money::MonthTotals t = money::totalsFor(expenses::all(), d.y, d.m);
        const money::BudgetStatus b = money::budgetStatus(budget, t.spent, d.y, d.m, today);
        glance::Row r = row(BudgetK, 6);
        const std::string& cur = expenses::currency();
        if (b.left >= 0) {
            r.text = money::format(b.left, cur) + " left in " + rtc::monthName(d.m - 1);
            r.detail = money::format(b.perDay, cur) + " a day";
        } else {
            r.text = money::format(-b.left, cur) + " over budget";
            r.detail = std::to_string(b.percentUsed) + "% used";
            r.warn = true;
        }
        pending_.push_back(r);
        break;
    }
    case 5: {   // habits
        if (!priv) break;
        const std::vector<Habit>& all = habits::all();
        const glance::HabitsToday h = glance::habitsToday(all, today);
        if (h.daily == 0) break;
        glance::Row r = row(HabitK, 7);
        char buf[48];
        if (h.done == h.daily) {
            snprintf(buf, sizeof buf, h.daily == 1 ? "Habit done today" : "All %d habits done today", h.daily);
            r.priority = 10;   // nothing to do: only if there's room
        } else {
            snprintf(buf, sizeof buf, "%d of %d habits done today", h.done, h.daily);
            r.detail = "next: " + all[h.next].name;
        }
        r.text = buf;
        pending_.push_back(r);
        break;
    }
    case 6: {   // countdowns
        if (!priv) break;
        int days = 0;
        const std::vector<Countdown>& all = countdowns::all();
        const int i = glance::nearestCountdown(all, today, nowMin, 7, &days);
        if (i < 0) break;
        glance::Row r = row(CountdownK, 8);
        r.text = all[i].title.empty() ? "Countdown" : all[i].title;
        if (days == 0) r.detail = all[i].hasTime ? "today at " + hm(all[i].time) : "today";
        else if (days == 1) r.detail = "tomorrow";
        else r.detail = "in " + std::to_string(days) + " days";
        pending_.push_back(r);
        break;
    }
    case 7: {   // journal
        if (!priv || journal::isProtected()) break;   // its own password: never on the home screen
        if (journal::all().empty()) break;   // not a journal user
        const std::vector<int> dates = journal::dates();
        const int streak = journalmath::currentStreak(dates, today);
        const JournalEntry* e = journal::find(today);
        if (e && (e->mood || !journalmath::blank(e->text))) break;   // written: nothing to nudge about
        glance::Row r = row(JournalK, 9);
        r.text = "No journal entry yet today";
        if (streak > 1) r.detail = std::to_string(streak) + "-day streak";
        pending_.push_back(r);
        break;
    }
    default: {   // done: show the most important, listed by kind
        int max = kMaxRows;
        if (debugFlag("/rows0")) max = 0;   // screenshots of the roomier layouts
        else if (debugFlag("/rows2")) max = 2;
        std::vector<glance::Row> chosen = glance::choose(pending_, max);
        std::stable_sort(chosen.begin(), chosen.end(), [](const glance::Row& a, const glance::Row& b) { return a.icon < b.icon; });
        rows_.clear();
        for (glance::Row& r : chosen) {
            Shown s;
            s.app = apps::find(kKindApp[r.icon]);
            s.row = std::move(r);
            rows_.push_back(std::move(s));
        }
        pending_.clear();
        stage_ = 0;
        ready_ = true;
        break;
    }
    }
}

void Glance::fit(Gfx& g, Shown& s, float w)
{
    s.fitW = w;
    const float leadW = s.row.lead.empty() ? 0 : g.measure(s.row.lead, 0, s.row.lead.size(), kTextScale) + 6;
    s.detail = fitText(g, s.row.detail, w * 0.4f, kDetailScale);
    const float detailW = s.detail.empty() ? 0 : g.measure(s.detail, 0, s.detail.size(), kDetailScale) + 12;
    s.text = fitText(g, s.row.text, w - kTextX - leadW - detailW, kTextScale);
}

void Glance::draw(Gfx& g, float x, float y, float w, float rowH)
{
    // Hidden while the lock screen is up (or on its way up): it's personal.
    if (lock::showing()) return;
    const s64 nowMs = (s64)rtc::nowMs();
    const u32 accent = g_dark ? kAccent : kAccentDeep;   // times
    for (int i = 0; i < (int)rows_.size(); i++) {
        Shown& s = rows_[i];
        const float ry = y + i * rowH;
        const float ty = ry + (rowH - g.lineHeight(kTextScale)) * 0.5f;
        const float dy = ry + (rowH - g.lineHeight(kDetailScale)) * 0.5f;
        if (i > 0) g.rect(x + kTextX, ry, w - kTextX, 1, inkA(0x14));
        if (s.app >= 0) {
            const AppInfo& a = apps::get(s.app);
            drawAppTile(g, a.icon, x, ry + (rowH - kIcon) * 0.5f - 1, kIcon, a.colorTop, a.colorBottom);
        }
        if (s.row.live == LiveFocus) {
            const pomo::State& p = services::pomodoro();
            char status[48];
            pomo::formatStatus(status, sizeof status, p, nowMs);
            g.circle(x + kTextX + 4, ry + rowH * 0.5f, 4, hex(pomo::phaseRgb(p.phase)));
            g.text(status, x + kTextX + 14, ty, kTextScale, p.running ? kInk : kInkSoft);
            char d[32];
            snprintf(d, sizeof d, "%d of %d done", p.done, services::pomodoroConfig().sessions);
            g.text(d, x + w, dy, kDetailScale, kInkSoft, Align::Right);
            continue;
        }
        if (s.row.live == LiveTimer) {
            const CountdownTimer* t = services::soonestTimer(nowMs);
            if (!t) continue;   // finished since the last rebuild
            char d[24];
            rtc::formatDuration(d, sizeof d, t->remaining(nowMs) + 999);   // whole seconds, rounded up
            const float lw = g.text(d, x + kTextX, ty, kTextScale, accent);
            g.textFit(t->label.empty() ? "Timer" : t->label.c_str(), x + kTextX + lw + 6, ty, w - kTextX - lw - 70,
                      kTextScale, kInk);
            g.text("left", x + w, dy, kDetailScale, kInkSoft, Align::Right);
            continue;
        }
        if (s.fitW != w) fit(g, s, w);
        float tx = x + kTextX;
        if (!s.row.lead.empty()) tx += g.text(s.row.lead.c_str(), tx, ty, kTextScale, accent) + 6;
        g.text(s.text.c_str(), tx, ty, kTextScale, kInk);
        if (!s.detail.empty())
            g.text(s.detail.c_str(), x + w, dy, kDetailScale, s.row.warn ? kDanger : kInkSoft, Align::Right);
    }
}
