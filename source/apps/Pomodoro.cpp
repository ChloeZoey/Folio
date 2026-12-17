#include "apps/Pomodoro.hpp"

#include <algorithm>
#include <cstdio>

namespace pomo {

namespace {
constexpr int64_t kMinuteMs = 60 * 1000LL;
// A phase that ended at most this long ago chains the next one from its end
// time; later than that (PocketOS was closed or asleep) the next one starts now.
constexpr int64_t kChainMs = 10 * 1000LL;
const Limit kLimits[FieldCount] = {{5, 90, 5}, {1, 30, 1}, {5, 60, 5}, {1, 8, 1}};
} // namespace

Limit limit(Field f) { return kLimits[f]; }

int& field(Config& c, Field f)
{
    switch (f) {
    case FWork: return c.workMin;
    case FShort: return c.shortMin;
    case FLong: return c.longMin;
    default: return c.sessions;
    }
}

void Config::clamp()
{
    for (int f = 0; f < FieldCount; f++) {
        int& v = field(*this, (Field)f);
        v = std::clamp(v, kLimits[f].min, kLimits[f].max);
    }
}

int adjust(Config& c, Field f, int dir)
{
    int& v = field(c, f);
    v = std::clamp(v + dir * kLimits[f].step, kLimits[f].min, kLimits[f].max);
    return v;
}

int64_t phaseMs(const Config& c, Phase p)
{
    switch (p) {
    case Work: return c.workMin * kMinuteMs;
    case ShortBreak: return c.shortMin * kMinuteMs;
    default: return c.longMin * kMinuteMs;
    }
}

const char* phaseName(Phase p)
{
    switch (p) {
    case Work: return "Focus";
    case ShortBreak: return "Short break";
    default: return "Long break";
    }
}

bool isBreak(Phase p) { return p != Work; }

void State::reset(const Config& c)
{
    phase = Work;
    done = 0;
    running = false;
    endMs = 0;
    phaseLenMs = remainingMs = phaseMs(c, Work);
}

bool State::pristine() const { return phase == Work && done == 0 && phaseFresh(); }

int64_t State::remaining(int64_t now) const
{
    return running ? std::max<int64_t>(0, endMs - now) : remainingMs;
}

float State::progress(int64_t now) const
{
    if (phaseLenMs <= 0) return 0;
    return std::clamp(1.0f - (float)remaining(now) / (float)phaseLenMs, 0.0f, 1.0f);
}

void State::start(int64_t now)
{
    if (running) return;
    if (remainingMs <= 0) remainingMs = phaseLenMs;
    endMs = now + remainingMs;
    running = true;
}

void State::pause(int64_t now)
{
    if (!running) return;
    remainingMs = remaining(now);
    running = false;
}

Phase State::upcoming(const Config& c) const
{
    if (phase != Work) return Work;
    return std::min(done + 1, c.sessions) >= c.sessions ? LongBreak : ShortBreak;
}

Transition State::advance(const Config& c, int64_t startAt, bool run, bool natural)
{
    Transition t;
    t.ended = phase;
    if (phase == Work) {
        t.completedWork = natural;
        t.workMinutes = natural ? (int)(phaseLenMs / kMinuteMs) : 0;
        t.next = upcoming(c);
        done = std::min(done + 1, c.sessions);
    } else {
        if (phase == LongBreak) done = 0;   // a new cycle
        t.next = Work;
    }
    phase = t.next;
    phaseLenMs = phaseMs(c, phase);
    running = run;
    t.started = run;
    if (run) {
        endMs = startAt + phaseLenMs;
        remainingMs = 0;
    } else {
        remainingMs = phaseLenMs;
    }
    return t;
}

Transition State::finish(const Config& c, int64_t now)
{
    const int64_t startAt = now - endMs <= kChainMs ? endMs : now;
    return advance(c, startAt, c.autoStart, true);
}

Transition State::skip(const Config& c, int64_t now)
{
    return advance(c, now, running, false);
}

void State::applyConfig(const Config& c)
{
    if (phase == Work) done = std::min(done, std::max(0, c.sessions - 1));
    else done = std::min(done, c.sessions);
    if (phaseFresh()) phaseLenMs = remainingMs = phaseMs(c, phase);
}

void DayStats::credit(int64_t today, int mins)
{
    if (day != today) {
        day = today;
        sessions = 0;
        minutes = 0;
    }
    sessions++;
    minutes += mins;
}

void formatStatus(char* out, size_t n, const State& s, int64_t now)
{
    if (s.phaseFresh()) {
        snprintf(out, n, "%s ready", phaseName(s.phase));
        return;
    }
    const int64_t sec = (s.remaining(now) + 999) / 1000;
    const int h = (int)(sec / 3600), m = (int)(sec / 60 % 60), x = (int)(sec % 60);
    char t[32];
    if (h > 0) snprintf(t, sizeof t, "%d:%02d:%02d", h, m, x);
    else snprintf(t, sizeof t, "%d:%02d", m, x);
    snprintf(out, n, "%s %s%s", phaseName(s.phase), t, s.running ? "" : " paused");
}

std::string ringTitle(const Config& c, const Transition& t)
{
    char buf[64];
    if (t.ended == Work)
        snprintf(buf, sizeof buf, "Focus done — take a %d-minute break", (int)(phaseMs(c, t.next) / kMinuteMs));
    else
        snprintf(buf, sizeof buf, "Break over — time to focus");
    return buf;
}

std::string ringDetail(const Config& c, const State& s, const Transition& t)
{
    char buf[64];
    if (t.ended == Work) {
        if (t.next == LongBreak) snprintf(buf, sizeof buf, "All %d sessions done: a long break", c.sessions);
        else snprintf(buf, sizeof buf, "Session %d of %d done", s.done, c.sessions);
    } else {
        snprintf(buf, sizeof buf, "Next: session %d of %d, %d minutes", s.done + 1, c.sessions, c.workMin);
    }
    return buf;
}

} // namespace pomo
