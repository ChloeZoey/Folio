// Host-side checks for the Pomodoro phase sequencing. Run: tools/test.sh
#include "apps/Pomodoro.hpp"
#include <cstdio>
#include <cstring>
int fails = 0;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

using namespace pomo;
static const int64_t M = 60 * 1000LL;

int main() {
    Config c;   // 25 / 5 / 15, 4 sessions, wait between phases
    State s;
    s.reset(c);
    CHECK(s.phase == Work && s.done == 0 && !s.running && s.pristine());
    CHECK(s.remaining(0) == 25 * M && s.progress(0) == 0.0f);
    CHECK(s.upcoming(c) == ShortBreak);

    // Start, pause half way, resume: wall-clock based.
    int64_t now = 1000000;
    s.start(now);
    CHECK(s.running && !s.pristine() && s.endMs == now + 25 * M);
    now += 10 * M;
    CHECK(s.remaining(now) == 15 * M);
    s.pause(now);
    CHECK(!s.running && s.remaining(now + 99 * M) == 15 * M);
    now += 3 * M;
    s.start(now);
    CHECK(s.endMs == now + 15 * M && !s.due(now + 15 * M - 1) && s.due(now + 15 * M));

    // Full cycle: W S W S W S W L W ...
    const Phase expect[] = {ShortBreak, Work, ShortBreak, Work, ShortBreak, Work, LongBreak, Work, ShortBreak};
    int credited = 0;
    for (int i = 0; i < 9; i++) {
        if (!s.running) s.start(now);
        now = s.endMs;
        CHECK(s.due(now));
        const Phase ended = s.phase;
        Transition t = s.finish(c, now);
        CHECK(t.ended == ended && t.next == expect[i] && s.phase == expect[i]);
        CHECK(!t.started && !s.running && s.remaining(now) == phaseMs(c, s.phase));
        CHECK(t.completedWork == (ended == Work));
        if (t.completedWork) { credited++; CHECK(t.workMinutes == 25); }
        if (i == 6) CHECK(s.done == 4);    // all dots filled during the long break
        if (i == 7) CHECK(s.done == 0);    // a new cycle after it
    }
    CHECK(credited == 5);

    // Auto-start chains from the end time when on time, from now when late.
    c.autoStart = true;
    s.reset(c);
    s.start(0);
    Transition t = s.finish(c, 25 * M + 500);
    CHECK(t.started && s.running && s.phase == ShortBreak && s.endMs == 30 * M);
    t = s.finish(c, 30 * M + 2 * 3600 * 1000LL);   // came back two hours later
    CHECK(t.started && s.phase == Work && s.endMs == 30 * M + 2 * 3600 * 1000LL + 25 * M);

    // Skip: advances the cycle, no stats credit, keeps running state.
    c.autoStart = false;
    s.reset(c);
    t = s.skip(c, 0);
    CHECK(t.ended == Work && t.next == ShortBreak && !t.completedWork && !s.running && s.done == 1);
    s.start(0);
    t = s.skip(c, 60 * 1000);
    CHECK(t.next == Work && s.running && s.endMs == 60 * 1000 + 25 * M);

    // Settings: limits, steps, and a phase that hasn't started takes the new length.
    Config d;
    CHECK(adjust(d, FWork, +1) == 30 && adjust(d, FShort, -1) == 4 && adjust(d, FSessions, +1) == 5);
    d.workMin = 90;
    CHECK(adjust(d, FWork, +1) == 90);
    d.sessions = 1;
    CHECK(adjust(d, FSessions, -1) == 1);
    d.workMin = 999; d.shortMin = -3;
    d.clamp();
    CHECK(d.workMin == 90 && d.shortMin == 1);
    Config e;
    s.reset(e);
    e.workMin = 50;
    s.applyConfig(e);
    CHECK(s.remaining(0) == 50 * M);
    s.start(0);
    e.workMin = 10;
    s.applyConfig(e);
    CHECK(s.remaining(M) == 49 * M);   // a running phase keeps its length
    // Fewer sessions than already done: the next work ends in a long break.
    e.sessions = 4;
    s.reset(e);
    for (int i = 0; i < 6; i++) s.skip(e, 0);   // W S W S W S -> work #4
    CHECK(s.phase == Work && s.done == 3);
    e.sessions = 2;
    s.applyConfig(e);
    CHECK(s.done == 1 && s.upcoming(e) == LongBreak);
    // One session per cycle: every break is a long one.
    Config one;
    one.sessions = 1;
    s.reset(one);
    CHECK(s.upcoming(one) == LongBreak);
    s.skip(one, 0);
    CHECK(s.phase == LongBreak && s.done == 1);
    s.skip(one, 0);
    CHECK(s.phase == Work && s.done == 0);

    // Daily stats reset on a new day.
    DayStats st;
    const int64_t day1 = 100 * 24 * 60 * M, day2 = day1 + 24 * 60 * M;
    st.credit(day1, 25);
    st.credit(day1, 25);
    CHECK(st.sessionsOn(day1) == 2 && st.minutesOn(day1) == 50);
    CHECK(st.sessionsOn(day2) == 0 && st.minutesOn(day2) == 0);
    st.credit(day2, 30);
    CHECK(st.sessionsOn(day2) == 1 && st.minutesOn(day2) == 30);

    // Ring texts.
    Config r;
    State rs;
    rs.reset(r);
    rs.start(0);
    t = rs.finish(r, 25 * M);
    CHECK(ringTitle(r, t) == "Focus done — take a 5-minute break");
    CHECK(ringDetail(r, rs, t) == "Session 1 of 4 done");
    rs.start(25 * M);
    t = rs.finish(r, 30 * M);
    CHECK(ringTitle(r, t) == "Break over — time to focus");
    CHECK(ringDetail(r, rs, t) == "Next: session 2 of 4, 25 minutes");
    for (int i = 0; i < 5; i++) rs.skip(r, 0);   // W S W S W -> long break
    CHECK(rs.phase == LongBreak);

    printf(fails ? "pomodoro: %d FAILED\n" : "pomodoro: all passed\n", fails);
    return fails != 0;
}
