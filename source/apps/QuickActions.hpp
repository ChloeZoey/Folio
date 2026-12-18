#pragma once
// Shortcuts into the apps: the launcher's long-press menu (iOS-style quick
// actions per app) and the C-stick quick menu both go through here, so
// "open the app, then start a new item" lives in one place.

#include <memory>
#include <string>
#include <vector>

#include "core/App.hpp"
#include "core/Sound.hpp"

namespace quick {

enum class Id {
    NewAlarm, Nightstand, WorldClocks,             // Clock
    NewTimer, FiveMinutes, Focus, Timers,          // Timer
    StopwatchStartStop, Lap, StopwatchReset,       // Stopwatch
    CalcTip, CalcUnits,                            // Calculator
    NewContact, ShareMyCard,                       // Contacts
    NewNote, NewScribble,                          // Notes
    NewEvent, Agenda,                              // Calendar
    NewTask, Upcoming,                             // To-Do
    NewCountdown, NewHabit, RecordMemo,            // Countdowns, Habits, Voice
    LevelSurface, LevelEdge, LevelAngle,           // Level
    Appearance, LockNow, Advanced,                 // Settings
    WriteJournal,                                  // Journal
    NewList, RecentList,                           // Lists
    NewExpense, ExpensesThisMonth,                 // Expenses
    StartSharing,                                  // Transfer
    NewLogin, GeneratePassword,                    // Passwords
    ShowCodes, AddCode,                            // 2FA Codes
    BeamReceive,                                   // Beam
    ScanQr,                                        // QR Scanner
    PlaySolitaire,                                 // Games
};

struct Action {
    Id id;
    std::string label;
    bool creates;   // makes something new (drawn with a "+")
};

// The quick actions for an app (catalog index), in menu order; may be empty.
// Labels can depend on state ("Start" / "Stop").
std::vector<Action> actionsFor(int appIndex);

// Runs one, opening its app first when it needs to (from wherever we are).
void run(App& app, Id id);

// Opens an app from the launcher, the way START then tapping its tile would
// (going home first). Returns the new scene, owned by App's stack, so a "new
// item" editor can be queued right behind it.
template <typename T> T* openApp(App& app)
{
    if (app.depth() > 1) app.goHome();
    auto scene = std::make_unique<T>();
    T* raw = scene.get();
    sound::play(Sfx::Open);
    app.push(std::move(scene));
    return raw;
}
void openApp(App& app, const char* name);

// Start/Stop the stopwatch where you are, with a toast.
void toggleStopwatch(App& app);

} // namespace quick
