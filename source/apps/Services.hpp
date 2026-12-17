#pragma once
// Background services that keep running while other apps are open:
// alarms, countdown timers, the Pomodoro focus cycle and the stopwatch. State is persisted so it
// survives closing PocketOS (times are stored as absolute clock values).
//
// The 3DS can't run homebrew in the background, so alarms and timers only
// ring while PocketOS is open (sleep mode is fine: they ring on wake).

#include <3ds/types.h>
#include <deque>
#include <string>
#include <vector>

#include "apps/Pomodoro.hpp"

class App;

struct Alarm {
    int id = 0;
    int hour = 7, minute = 0;
    u8 days = 0;             // bit 0 = Sunday ... bit 6 = Saturday; 0 = one-time
    bool enabled = true;
    std::string label;
    s64 snoozeUntil = 0;     // console-clock ms; 0 = not snoozed
    int sound = 0;           // ringtone (sound::toneName); 0 = Classic
};

struct CountdownTimer {
    int id = 0;
    std::string label;
    s64 durationMs = 0;
    s64 endMs = 0;           // valid while running
    s64 remainingMs = 0;     // valid while paused
    bool running = false;
    bool finished = false;

    s64 remaining(s64 now) const;
    float progress(s64 now) const;   // 1 = full, 0 = done
};

struct Stopwatch {
    bool running = false;
    s64 startMs = 0;           // when the current run started
    s64 accumulatedMs = 0;     // time from earlier runs
    std::vector<s64> laps;     // total elapsed at each lap press

    s64 elapsed(s64 now) const { return accumulatedMs + (running ? now - startMs : 0); }
};

struct WorldCity {
    std::string name;
    int utcOffset = 0;   // minutes, standard time
    bool dst = false;    // daylight saving currently in effect (+1 hour)

    int offsetNow() const { return utcOffset + (dst ? 60 : 0); }
};

// Built-in list of cities for the world clock / time zone pickers.
struct CityInfo { const char* name; int utcOffset; };
const CityInfo* cityCatalog(int* count);

struct Ring {
    enum Kind { AlarmRing, TimerRing, FocusRing } kind;
    int id;              // alarm or timer id (0 for the focus timer)
    std::string title;
    std::string detail;
    int tone = 0;        // ringtone to play
    // FocusRing: the phase that comes next, and whether it already started.
    int phase = 0;
    bool autoStarted = false;
};

namespace services {

void init();
void tick(App& app);   // once per frame

// Alarms
std::vector<Alarm>& alarms();
void saveAlarms();
int newAlarmId();
const Alarm* nextAlarm(s64 now, s64* whenOut);   // soonest upcoming enabled alarm
s64 nextRing(const Alarm& a, s64 now);           // when it rings next, 0 = off
void snooze(int alarmId, int minutes);
std::string describeDays(u8 days);   // "Weekdays", "Every day", "Mon Wed", "Once"

// Timers
std::vector<CountdownTimer>& timers();
void saveTimers();
int newTimerId();
const CountdownTimer* soonestTimer(s64 now);   // running timer finishing first

// Pomodoro focus timer (one, shared by the Timer app's Focus tab). Saved to
// pomodoro.json with its settings and today's stats; rings at each phase end.
pomo::Config& pomodoroConfig();
pomo::State& pomodoro();
pomo::DayStats& pomodoroStats();
void savePomodoro();
bool pomodoroActive();   // a cycle is under way (running, paused or waiting mid-cycle)

// Stopwatch
Stopwatch& stopwatch();
void saveStopwatch();

// World clocks
std::vector<WorldCity>& worldCities();
void saveWorldCities();

// Ringing alerts waiting to be shown.
bool ringShowing();
void setRingShowing(bool showing);

} // namespace services
