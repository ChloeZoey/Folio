#pragma once
// Pomodoro (focus timer) phase sequencing: work -> short break -> work ...
// and a long break after every N work sessions. Pure logic on wall-clock
// milliseconds, with no 3DS dependencies, so it is unit-tested on the PC
// (tests/pomodoro_test.cpp). Services runs it in the background and rings at
// each phase end; the Timer app's Focus tab draws and controls it.

#include <cstddef>
#include <cstdint>
#include <string>

namespace pomo {

enum Phase { Work = 0, ShortBreak = 1, LongBreak = 2 };

// Phase colours (0xRRGGBB): tomato for focus, teal-green for breaks.
constexpr uint32_t kWorkRgb = 0xE5533D, kBreakRgb = 0x1FA38A;
inline uint32_t phaseRgb(int p) { return p == Work ? kWorkRgb : kBreakRgb; }

struct Config {
    int workMin = 25;
    int shortMin = 5;
    int longMin = 15;
    int sessions = 4;          // work sessions before a long break
    bool autoStart = false;    // start the next phase by itself, or wait for Start

    void clamp();              // keeps every value in its allowed range
};

// Allowed ranges and the -/+ step of each setting.
struct Limit { int min, max, step; };
enum Field { FWork = 0, FShort, FLong, FSessions, FieldCount };
Limit limit(Field f);
int& field(Config& c, Field f);
int adjust(Config& c, Field f, int dir);   // dir -1 / +1; returns the new value

int64_t phaseMs(const Config& c, Phase p);
const char* phaseName(Phase p);           // "Focus", "Short break", "Long break"
bool isBreak(Phase p);

// What happened when a phase ended (or was skipped).
struct Transition {
    Phase ended = Work;
    Phase next = Work;
    bool completedWork = false;   // a focus session ran to the end (counts in today's stats)
    int workMinutes = 0;          // its length, when completedWork
    bool started = false;         // the next phase is already running
};

struct State {
    Phase phase = Work;
    int done = 0;              // work sessions finished in this cycle (0..sessions)
    bool running = false;
    int64_t endMs = 0;         // valid while running
    int64_t remainingMs = 0;   // valid while not running
    int64_t phaseLenMs = 0;    // length of the current phase (for progress)

    // A fresh state at the start of a cycle (Work, nothing done, waiting).
    void reset(const Config& c);
    // True when nothing has happened yet in this cycle: the Start button
    // would begin session 1 and Reset has nothing to undo.
    bool pristine() const;
    // The current phase hasn't been started (or was just set up and is waiting).
    bool phaseFresh() const { return !running && remainingMs == phaseLenMs; }

    int64_t remaining(int64_t now) const;
    float progress(int64_t now) const;   // 0 = just started, 1 = phase over
    bool due(int64_t now) const { return running && now >= endMs; }

    void start(int64_t now);
    void pause(int64_t now);
    void toggle(int64_t now) { running ? pause(now) : start(now); }

    // The phase ran out at endMs (call when due()). The next phase starts on
    // its own if c.autoStart, timed from the moment this one ended when that
    // was recent (so the cycle doesn't drift) or from `now` when PocketOS
    // wasn't running then; otherwise it waits for start().
    Transition finish(const Config& c, int64_t now);
    // Moves on to the next phase now. The cycle advances as if the phase had
    // ended (a skipped focus session still fills its dot), but it doesn't
    // count in today's stats. Keeps running if it was running.
    Transition skip(const Config& c, int64_t now);

    // After the settings change: a phase that hasn't started takes the new length.
    void applyConfig(const Config& c);

    // The phase after the current one, given the current progress.
    Phase upcoming(const Config& c) const;

private:
    Transition advance(const Config& c, int64_t startAt, bool run, bool natural);
};

// Focus sessions completed today. `day` is the day's start (rtc::dayStart);
// numbers from an earlier day read as zero.
struct DayStats {
    int64_t day = 0;
    int sessions = 0;
    int minutes = 0;

    void credit(int64_t today, int minutes);
    int sessionsOn(int64_t today) const { return day == today ? sessions : 0; }
    int minutesOn(int64_t today) const { return day == today ? minutes : 0; }
};

// One-line status for other screens: "Focus 12:34", "Short break 4:10 paused",
// "Focus ready".
void formatStatus(char* out, size_t n, const State& s, int64_t now);

// Ring texts for a transition, e.g. "Focus done — take a 5-minute break".
std::string ringTitle(const Config& c, const Transition& t);
std::string ringDetail(const Config& c, const State& s, const Transition& t);

} // namespace pomo
