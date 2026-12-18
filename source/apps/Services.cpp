#include "apps/Services.hpp"

#include <algorithm>
#include <memory>

#include "apps/RingScene.hpp"
#include "core/App.hpp"
#include "core/Clock.hpp"
#include "core/Json.hpp"
#include "core/Settings.hpp"
#include "core/Storage.hpp"
#include "core/Volume.hpp"

namespace {

std::vector<Alarm> g_alarms;
std::vector<CountdownTimer> g_timers;
Stopwatch g_stopwatch;
pomo::Config g_pomoConfig;
pomo::State g_pomo;
pomo::DayStats g_pomoStats;
std::vector<WorldCity> g_cities;
std::deque<Ring> g_pending;
bool g_ringShowing = false;
s64 g_lastCheck = 0;

// Alarms missed by more than this (e.g. console asleep) are skipped.
constexpr s64 kMaxLateMs = 30 * rtc::kMinuteMs;

const char* const kAlarmsFile = "alarms.json";
const char* const kTimersFile = "timers.json";
const char* const kStopwatchFile = "stopwatch.json";
const char* const kCitiesFile = "worldclock.json";
const char* const kPomodoroFile = "pomodoro.json";

void loadAlarms()
{
    json::Ref root = json::load(storage::path(kAlarmsFile));
    if (!root || !json_is_array(root.get())) return;
    size_t i;
    json_t* v;
    json_array_foreach(root.get(), i, v) {
        Alarm a;
        a.id = (int)json::integer(v, "id");
        a.hour = (int)json::integer(v, "hour", 7);
        a.minute = (int)json::integer(v, "minute");
        a.days = (u8)json::integer(v, "days");
        a.enabled = json::boolean(v, "enabled", true);
        a.label = json::str(v, "label");
        a.snoozeUntil = json::integer(v, "snoozeUntil");
        a.sound = (int)json::integer(v, "sound");   // older files: Classic
        g_alarms.push_back(a);
    }
}

void loadTimers()
{
    json::Ref root = json::load(storage::path(kTimersFile));
    if (!root || !json_is_array(root.get())) return;
    size_t i;
    json_t* v;
    json_array_foreach(root.get(), i, v) {
        CountdownTimer t;
        t.id = (int)json::integer(v, "id");
        t.label = json::str(v, "label");
        t.durationMs = json::integer(v, "durationMs");
        t.endMs = json::integer(v, "endMs");
        t.remainingMs = json::integer(v, "remainingMs");
        t.running = json::boolean(v, "running");
        t.finished = json::boolean(v, "finished");
        g_timers.push_back(t);
    }
}

void loadStopwatch()
{
    json::Ref root = json::load(storage::path(kStopwatchFile));
    if (!root) return;
    json_t* r = root.get();
    g_stopwatch.running = json::boolean(r, "running");
    g_stopwatch.startMs = json::integer(r, "startMs");
    g_stopwatch.accumulatedMs = json::integer(r, "accumulatedMs");
    size_t i;
    json_t* v;
    json_array_foreach(json_object_get(r, "laps"), i, v) {
        if (json_is_integer(v)) g_stopwatch.laps.push_back(json_integer_value(v));
    }
}

void loadPomodoro()
{
    g_pomo.reset(g_pomoConfig);
    json::Ref root = json::load(storage::path(kPomodoroFile));
    if (!root || !json_is_object(root.get())) return;
    json_t* r = root.get();
    if (json_t* c = json_object_get(r, "config")) {
        g_pomoConfig.workMin = (int)json::integer(c, "workMin", g_pomoConfig.workMin);
        g_pomoConfig.shortMin = (int)json::integer(c, "shortMin", g_pomoConfig.shortMin);
        g_pomoConfig.longMin = (int)json::integer(c, "longMin", g_pomoConfig.longMin);
        g_pomoConfig.sessions = (int)json::integer(c, "sessions", g_pomoConfig.sessions);
        g_pomoConfig.autoStart = json::boolean(c, "autoStart", g_pomoConfig.autoStart);
        g_pomoConfig.clamp();
    }
    g_pomo.reset(g_pomoConfig);
    if (json_t* s = json_object_get(r, "state")) {
        g_pomo.phase = (pomo::Phase)std::clamp((int)json::integer(s, "phase"), 0, 2);
        g_pomo.done = std::clamp((int)json::integer(s, "done"), 0, g_pomoConfig.sessions);
        g_pomo.running = json::boolean(s, "running");
        g_pomo.endMs = json::integer(s, "endMs");
        g_pomo.phaseLenMs = json::integer(s, "phaseLenMs", pomo::phaseMs(g_pomoConfig, g_pomo.phase));
        g_pomo.remainingMs = json::integer(s, "remainingMs", g_pomo.phaseLenMs);
        if (g_pomo.phaseLenMs <= 0) g_pomo.reset(g_pomoConfig);
    }
    if (json_t* st = json_object_get(r, "today")) {
        g_pomoStats.day = json::integer(st, "day");
        g_pomoStats.sessions = (int)json::integer(st, "sessions");
        g_pomoStats.minutes = (int)json::integer(st, "minutes");
    }
}

void loadCities()
{
    json::Ref root = json::load(storage::path(kCitiesFile));
    if (!root || !json_is_array(root.get())) {
        // Sensible first-run picks; the user can change them.
        g_cities = {{"London", 0, false}, {"New York", -300, false}, {"Tokyo", 540, false}};
        return;
    }
    size_t i;
    json_t* v;
    json_array_foreach(root.get(), i, v) {
        WorldCity c;
        c.name = json::str(v, "name");
        c.utcOffset = (int)json::integer(v, "utcOffset");
        c.dst = json::boolean(v, "dst");
        g_cities.push_back(c);
    }
}

bool dayMatches(u8 days, int weekday) { return days == 0 || (days & (1 << weekday)); }

void queueRing(Ring r)
{
    for (const Ring& p : g_pending)
        if (p.kind == r.kind && p.id == r.id) return;
    g_pending.push_back(std::move(r));
}

void checkAlarms(s64 now)
{
    if (g_lastCheck == 0) g_lastCheck = now;
    if (now - g_lastCheck < 250) return;
    const s64 from = g_lastCheck, to = now;
    g_lastCheck = now;

    bool changed = false;
    for (Alarm& a : g_alarms) {
        if (!a.enabled) continue;
        char time[16];
        rtc::formatHM(time, sizeof time, a.hour, a.minute, settings().use24h);
        Ring ring{Ring::AlarmRing, a.id, a.label.empty() ? "Alarm" : a.label, time, a.sound};

        if (a.snoozeUntil) {
            if (now >= a.snoozeUntil) {
                const s64 due = a.snoozeUntil;
                a.snoozeUntil = 0;
                if (a.days == 0) a.enabled = false;   // one-time alarm is used up
                changed = true;
                if (now - due <= kMaxLateMs) queueRing(ring);
            }
            continue;
        }
        // Did today's or yesterday's trigger time pass since the last check?
        for (s64 day = rtc::dayStart(to); day >= rtc::dayStart(from) - rtc::kDayMs; day -= rtc::kDayMs) {
            s64 t = day + a.hour * rtc::kHourMs + a.minute * rtc::kMinuteMs;
            if (t > from && t <= to && dayMatches(a.days, rtc::weekdayOf(t))) {
                if (to - t <= kMaxLateMs) queueRing(ring);
                if (a.days == 0) a.enabled = false;   // one-time alarm
                changed = true;
                break;
            }
        }
    }
    if (changed) services::saveAlarms();
}

void checkTimers(s64 now)
{
    bool changed = false;
    for (CountdownTimer& t : g_timers) {
        if (t.running && now >= t.endMs) {
            t.running = false;
            t.finished = true;
            t.remainingMs = 0;
            changed = true;
            char d[24];
            rtc::formatDuration(d, sizeof d, t.durationMs);
            queueRing({Ring::TimerRing, t.id, t.label.empty() ? "Timer done" : t.label,
                       std::string(d) + " timer finished", settings().timerSound});
        }
    }
    if (changed) services::saveTimers();
}

void checkPomodoro(s64 now)
{
    if (!g_pomo.due(now)) return;
    const s64 endedAt = g_pomo.endMs;
    const pomo::Transition t = g_pomo.finish(g_pomoConfig, now);
    if (t.completedWork) g_pomoStats.credit(rtc::dayStart(endedAt), t.workMinutes);
    services::savePomodoro();
    Ring r{Ring::FocusRing, 0, pomo::ringTitle(g_pomoConfig, t), pomo::ringDetail(g_pomoConfig, g_pomo, t),
           settings().timerSound};
    r.phase = t.next;
    r.autoStarted = t.started;
    queueRing(r);
}

// An alarm switched on (or added) or a timer started, wherever it was done
// (Clock, Timer, the launcher's quick actions, the C-stick menu): with the
// volume slider at zero it would ring silently, so say so once, then.
struct ActiveCounts {
    int alarms = -1, timers = 0;
    bool focus = false;
};
ActiveCounts g_active;

void checkVolume(App& app)
{
    ActiveCounts c;
    c.alarms = 0;
    for (const Alarm& a : g_alarms) c.alarms += a.enabled ? 1 : 0;
    for (const CountdownTimer& t : g_timers) c.timers += t.running ? 1 : 0;
    c.focus = g_pomo.running;
    const ActiveCounts was = g_active;
    g_active = c;
    if (was.alarms < 0) return;   // the first frame: what was already on when Folio started
    if (c.alarms > was.alarms) volume::warnIfSilent(app, volume::What::Alarm);
    else if (c.timers > was.timers) volume::warnIfSilent(app, volume::What::Timer);
    else if (c.focus && !was.focus) volume::warnIfSilent(app, volume::What::Focus);
}

const CityInfo kCities[] = {
    {"Honolulu", -600}, {"Anchorage", -540}, {"Los Angeles", -480}, {"Vancouver", -480},
    {"Denver", -420}, {"Phoenix", -420}, {"Chicago", -360}, {"Mexico City", -360},
    {"New York", -300}, {"Toronto", -300}, {"Halifax", -240}, {"St. John's", -210},
    {"Sao Paulo", -180}, {"Buenos Aires", -180}, {"Reykjavik", 0}, {"London", 0},
    {"Lisbon", 0}, {"Paris", 60}, {"Berlin", 60}, {"Rome", 60}, {"Madrid", 60},
    {"Lagos", 60}, {"Cairo", 120}, {"Athens", 120}, {"Johannesburg", 120},
    {"Istanbul", 180}, {"Moscow", 180}, {"Nairobi", 180}, {"Tehran", 210}, {"Dubai", 240},
    {"Karachi", 300}, {"Delhi", 330}, {"Kathmandu", 345}, {"Dhaka", 360}, {"Bangkok", 420},
    {"Jakarta", 420}, {"Beijing", 480}, {"Hong Kong", 480}, {"Singapore", 480},
    {"Perth", 480}, {"Seoul", 540}, {"Tokyo", 540}, {"Adelaide", 570}, {"Sydney", 600},
    {"Auckland", 720},
};

} // namespace

const CityInfo* cityCatalog(int* count)
{
    *count = (int)(sizeof kCities / sizeof kCities[0]);
    return kCities;
}

s64 CountdownTimer::remaining(s64 now) const
{
    if (finished) return 0;
    return running ? std::max<s64>(0, endMs - now) : remainingMs;
}

float CountdownTimer::progress(s64 now) const
{
    if (durationMs <= 0) return 0;
    return (float)remaining(now) / (float)durationMs;
}

namespace services {

void init()
{
    loadAlarms();
    loadTimers();
    loadStopwatch();
    loadCities();
    loadPomodoro();
}

void tick(App& app)
{
    const s64 now = (s64)rtc::nowMs();
    checkAlarms(now);
    checkTimers(now);
    checkPomodoro(now);
    checkVolume(app);

    if (!g_ringShowing && !g_pending.empty()) {
        Ring r = g_pending.front();
        g_pending.pop_front();
        g_ringShowing = true;
        app.push(std::make_unique<RingScene>(r));
    }
}

std::vector<Alarm>& alarms() { return g_alarms; }

void saveAlarms()
{
    json::Ref root(json_array());
    for (const Alarm& a : g_alarms) {
        json_t* o = json_object();
        json::set(o, "id", a.id);
        json::set(o, "hour", a.hour);
        json::set(o, "minute", a.minute);
        json::set(o, "days", (int)a.days);
        json::set(o, "enabled", a.enabled);
        json::set(o, "label", a.label);
        json::set(o, "snoozeUntil", (long long)a.snoozeUntil);
        json::set(o, "sound", a.sound);
        json_array_append_new(root.get(), o);
    }
    json::save(storage::path(kAlarmsFile), root.get());
}

int newAlarmId()
{
    int id = 1;
    for (const Alarm& a : g_alarms) id = std::max(id, a.id + 1);
    return id;
}

s64 nextRing(const Alarm& a, s64 now)
{
    if (!a.enabled) return 0;
    if (a.snoozeUntil) return a.snoozeUntil;
    for (int d = 0; d <= 7; d++) {
        s64 c = rtc::dayStart(now) + d * rtc::kDayMs + a.hour * rtc::kHourMs + a.minute * rtc::kMinuteMs;
        if (c > now && dayMatches(a.days, rtc::weekdayOf(c))) return c;
    }
    return 0;
}

const Alarm* nextAlarm(s64 now, s64* whenOut)
{
    const Alarm* best = nullptr;
    s64 bestT = 0;
    for (const Alarm& a : g_alarms) {
        const s64 t = nextRing(a, now);
        if (t && (!best || t < bestT)) { best = &a; bestT = t; }
    }
    if (whenOut) *whenOut = bestT;
    return best;
}

void snooze(int alarmId, int minutes)
{
    for (Alarm& a : g_alarms) {
        if (a.id != alarmId) continue;
        a.enabled = true;   // a one-time alarm stays alive while snoozed
        a.snoozeUntil = (s64)rtc::nowMs() + minutes * rtc::kMinuteMs;
    }
    saveAlarms();
}

std::string describeDays(u8 days)
{
    if (days == 0) return "Once";
    if (days == 0x7F) return "Every day";
    if (days == 0x3E) return "Weekdays";
    if (days == 0x41) return "Weekends";
    static const char* const kShort[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    std::string out;
    for (int i = 0; i < 7; i++) {
        if (!(days & (1 << i))) continue;
        if (!out.empty()) out += " ";
        out += kShort[i];
    }
    return out;
}

std::vector<CountdownTimer>& timers() { return g_timers; }

void saveTimers()
{
    json::Ref root(json_array());
    for (const CountdownTimer& t : g_timers) {
        json_t* o = json_object();
        json::set(o, "id", t.id);
        json::set(o, "label", t.label);
        json::set(o, "durationMs", (long long)t.durationMs);
        json::set(o, "endMs", (long long)t.endMs);
        json::set(o, "remainingMs", (long long)t.remainingMs);
        json::set(o, "running", t.running);
        json::set(o, "finished", t.finished);
        json_array_append_new(root.get(), o);
    }
    json::save(storage::path(kTimersFile), root.get());
}

int newTimerId()
{
    int id = 1;
    for (const CountdownTimer& t : g_timers) id = std::max(id, t.id + 1);
    return id;
}

const CountdownTimer* soonestTimer(s64 now)
{
    const CountdownTimer* best = nullptr;
    for (const CountdownTimer& t : g_timers)
        if (t.running && (!best || t.remaining(now) < best->remaining(now))) best = &t;
    return best;
}

pomo::Config& pomodoroConfig() { return g_pomoConfig; }
pomo::State& pomodoro() { return g_pomo; }
pomo::DayStats& pomodoroStats() { return g_pomoStats; }
bool pomodoroActive() { return !g_pomo.pristine(); }

void savePomodoro()
{
    json::Ref root(json_object());
    json_t* r = root.get();
    json_t* c = json_object();
    json::set(c, "workMin", g_pomoConfig.workMin);
    json::set(c, "shortMin", g_pomoConfig.shortMin);
    json::set(c, "longMin", g_pomoConfig.longMin);
    json::set(c, "sessions", g_pomoConfig.sessions);
    json::set(c, "autoStart", g_pomoConfig.autoStart);
    json_object_set_new(r, "config", c);
    json_t* s = json_object();
    json::set(s, "phase", (int)g_pomo.phase);
    json::set(s, "done", g_pomo.done);
    json::set(s, "running", g_pomo.running);
    json::set(s, "endMs", (long long)g_pomo.endMs);
    json::set(s, "remainingMs", (long long)g_pomo.remainingMs);
    json::set(s, "phaseLenMs", (long long)g_pomo.phaseLenMs);
    json_object_set_new(r, "state", s);
    json_t* st = json_object();
    json::set(st, "day", (long long)g_pomoStats.day);
    json::set(st, "sessions", g_pomoStats.sessions);
    json::set(st, "minutes", g_pomoStats.minutes);
    json_object_set_new(r, "today", st);
    json::save(storage::path(kPomodoroFile), r);
}

Stopwatch& stopwatch() { return g_stopwatch; }

void saveStopwatch()
{
    json::Ref root(json_object());
    json_t* r = root.get();
    json::set(r, "running", g_stopwatch.running);
    json::set(r, "startMs", (long long)g_stopwatch.startMs);
    json::set(r, "accumulatedMs", (long long)g_stopwatch.accumulatedMs);
    json_t* laps = json_array();
    for (s64 l : g_stopwatch.laps) json_array_append_new(laps, json_integer(l));
    json_object_set_new(r, "laps", laps);
    json::save(storage::path(kStopwatchFile), r);
}

std::vector<WorldCity>& worldCities() { return g_cities; }

void saveWorldCities()
{
    json::Ref root(json_array());
    for (const WorldCity& c : g_cities) {
        json_t* o = json_object();
        json::set(o, "name", c.name);
        json::set(o, "utcOffset", c.utcOffset);
        json::set(o, "dst", c.dst);
        json_array_append_new(root.get(), o);
    }
    json::save(storage::path(kCitiesFile), root.get());
}

bool ringShowing() { return g_ringShowing; }
void setRingShowing(bool showing) { g_ringShowing = showing; }

} // namespace services
