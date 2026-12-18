#include "apps/QuickActions.hpp"

#include <3ds.h>
#include <cstdio>

#include "apps/AppRegistry.hpp"
#include "apps/BeamScene.hpp"
#include "qr/QrScannerScene.hpp"
#include "apps/CalculatorScene.hpp"
#include "apps/CalendarScene.hpp"
#include "apps/CodesScene.hpp"
#include "apps/GeneratorScene.hpp"
#include "apps/PasswordsScene.hpp"
#include "apps/ClockScene.hpp"
#include "apps/ContactsScene.hpp"
#include "apps/CountdownsScene.hpp"
#include "apps/DataStores.hpp"
#include "apps/ExpensesScene.hpp"
#include "apps/HabitsScene.hpp"
#include "apps/JournalScene.hpp"
#include "apps/LevelScene.hpp"
#include "apps/ListStore.hpp"
#include "apps/ListsScene.hpp"
#include "apps/MemosScene.hpp"
#include "apps/NightstandScene.hpp"
#include "apps/NotesScene.hpp"
#include "apps/Services.hpp"
#include "apps/SettingsScene.hpp"
#include "apps/TimerScene.hpp"
#include "apps/TodoScene.hpp"
#include "apps/TransferScene.hpp"
#include "core/Clock.hpp"
#include "games/GameList.hpp"
#include "games/GamesScene.hpp"
#include "games/SolitaireScene.hpp"
#include "core/Lock.hpp"
#include "core/Settings.hpp"
#include "scenes/ActionSheetScene.hpp"

namespace quick {

namespace {

constexpr int kMaxTimers = 8;   // as in the Timer app

void startTimer(App& app, s64 ms, const char* label)
{
    auto& timers = services::timers();
    if ((int)timers.size() >= kMaxTimers) {
        sound::play(Sfx::Error);
        app.toast("You can run up to 8 timers");
        return;
    }
    CountdownTimer t;
    t.id = services::newTimerId();
    t.label = label;
    t.durationMs = ms;
    t.endMs = (s64)rtc::nowMs() + ms;
    t.running = true;
    timers.push_back(t);
    services::saveTimers();
    sound::play(Sfx::Success);
    app.toast("5-minute timer started");
}

void toggleFocus(App& app)
{
    pomo::State& p = services::pomodoro();
    const s64 now = (s64)rtc::nowMs();
    p.toggle(now);
    services::savePomodoro();
    sound::play(p.running ? Sfx::Success : Sfx::Toggle);
    char status[48], msg[96];
    pomo::formatStatus(status, sizeof status, p, now);
    snprintf(msg, sizeof msg, "%s: %s", p.running ? "Focus timer running" : "Focus timer paused", status);
    app.toast(msg);
}

void lap(App& app)
{
    Stopwatch& sw = services::stopwatch();
    if (!sw.running) return;
    const s64 at = sw.elapsed((s64)rtc::nowMs());
    sw.laps.push_back(at);
    services::saveStopwatch();
    sound::play(Sfx::Tap);
    char t[24], msg[48];
    rtc::formatDuration(t, sizeof t, at, true);
    snprintf(msg, sizeof msg, "Lap %d at %s", (int)sw.laps.size(), t);
    app.toast(msg);
}

void appearance(App& app)
{
    sound::play(Sfx::Open);
    app.push(std::make_unique<ActionSheetScene>(
        "Appearance", std::vector<std::string>{"Light", "Dark", "Auto (dark from 8 PM to 7 AM)"},
        settings().theme % 3, [](App&, int pick) {
            if (pick < 0) return;
            settings().theme = pick;
            settings().save();
        }));
}

} // namespace

std::vector<Action> actionsFor(int appIndex)
{
    std::vector<Action> a;
    if (appIndex < 0 || appIndex >= apps::count()) return a;
    switch (apps::get(appIndex).icon) {
    case IconId::Clock:
        a.push_back({Id::NewAlarm, "New alarm", true});
        a.push_back({Id::Nightstand, "Nightstand", false});
        a.push_back({Id::WorldClocks, "World clocks", false});
        break;
    case IconId::Timer: {
        a.push_back({Id::NewTimer, "New timer", true});
        a.push_back({Id::FiveMinutes, "Start 5-minute timer", false});
        const pomo::State& p = services::pomodoro();
        a.push_back({Id::Focus, p.running ? "Pause focus" : p.pristine() ? "Start focus" : "Resume focus", false});
        if (!services::timers().empty()) a.push_back({Id::Timers, "Running timers", false});
        break;
    }
    case IconId::Stopwatch: {
        const Stopwatch& sw = services::stopwatch();
        a.push_back({Id::StopwatchStartStop, sw.running ? "Stop" : sw.elapsed((s64)rtc::nowMs()) > 0 ? "Resume" : "Start", false});
        if (sw.running) a.push_back({Id::Lap, "Lap", false});
        else if (sw.elapsed((s64)rtc::nowMs()) > 0) a.push_back({Id::StopwatchReset, "Reset", false});
        break;
    }
    case IconId::Calculator:
        a.push_back({Id::CalcTip, "Tip calculator", false});
        a.push_back({Id::CalcUnits, "Unit converter", false});
        break;
    case IconId::Contacts:
        a.push_back({Id::NewContact, "New contact", true});
        a.push_back({Id::ShareMyCard, "Share my card", false});
        break;
    case IconId::Notes:
        a.push_back({Id::NewNote, "New note", true});
        a.push_back({Id::NewScribble, "New scribble", true});
        break;
    case IconId::Calendar:
        a.push_back({Id::NewEvent, "New event", true});
        a.push_back({Id::Agenda, "Agenda", false});
        break;
    case IconId::Todo:
        a.push_back({Id::NewTask, "New task", true});
        a.push_back({Id::Upcoming, "Upcoming", false});
        break;
    case IconId::Countdowns: a.push_back({Id::NewCountdown, "New countdown", true}); break;
    case IconId::Habits: a.push_back({Id::NewHabit, "New habit", true}); break;
    case IconId::Mic: a.push_back({Id::RecordMemo, "Record a memo", true}); break;
    case IconId::Journal: a.push_back({Id::WriteJournal, "Write today's entry", true}); break;
    case IconId::Level:
        a.push_back({Id::LevelSurface, "Bubble level", false});
        a.push_back({Id::LevelEdge, "Edge level", false});
        a.push_back({Id::LevelAngle, "Angle finder", false});
        break;
    case IconId::Settings:
        a.push_back({Id::Appearance, "Appearance", false});
        if (lock::enabled()) a.push_back({Id::LockNow, "Lock now", false});
        a.push_back({Id::Advanced, "Advanced", false});
        break;
    case IconId::Lists:
        a.push_back({Id::NewList, "New list", true});
        if (const CheckList* l = lists::mostRecent()) a.push_back({Id::RecentList, "Open " + (l->name.empty() ? std::string("last list") : l->name), false});
        break;
    case IconId::Expenses:
        a.push_back({Id::NewExpense, "Add expense", true});
        a.push_back({Id::ExpensesThisMonth, "This month", false});
        break;
    case IconId::Transfer: a.push_back({Id::StartSharing, "Start sharing", false}); break;
    // Both open their app, which asks for its password first.
    case IconId::Key:
        a.push_back({Id::NewLogin, "New login", true});
        a.push_back({Id::GeneratePassword, "Generate a password", false});   // no password needed
        break;
    case IconId::Shield:
        a.push_back({Id::ShowCodes, "Show 2FA codes", false});
        a.push_back({Id::AddCode, "Add an account", true});
        break;
    case IconId::Beam: a.push_back({Id::BeamReceive, "Receive", false}); break;
    case IconId::Qr: a.push_back({Id::ScanQr, "Scan", false}); break;
    case IconId::Games:
        a.push_back({Id::PlaySolitaire, SolitaireScene::hasGameInProgress() ? "Continue Solitaire" : "Play Solitaire", false});
        break;
    default: break;
    }
    return a;
}

void run(App& app, Id id)
{
    switch (id) {
    case Id::NewAlarm: openApp<ClockScene>(app)->newAlarm(app); break;
    case Id::Nightstand:
        openApp<ClockScene>(app);
        app.push(std::make_unique<NightstandScene>());
        break;
    case Id::WorldClocks: openApp<ClockScene>(app)->showTab(1); break;
    case Id::NewTimer: openApp<TimerScene>(app)->showTab(0); break;
    case Id::FiveMinutes: startTimer(app, 5 * 60 * 1000, "5 minutes"); break;
    case Id::Focus: toggleFocus(app); break;
    case Id::Timers: openApp<TimerScene>(app)->showTab(1); break;
    case Id::StopwatchStartStop: toggleStopwatch(app); break;
    case Id::Lap: lap(app); break;
    case Id::StopwatchReset:
        services::stopwatch() = Stopwatch{};
        services::saveStopwatch();
        sound::play(Sfx::Close);
        app.toast("Stopwatch reset");
        break;
    case Id::CalcTip: openApp<CalculatorScene>(app)->showMode(CalcModesView::Tip); break;
    case Id::CalcUnits: openApp<CalculatorScene>(app)->showMode(CalcModesView::Units); break;
    case Id::NewContact: {
        openApp<ContactsScene>(app);
        Contact c;
        c.id = contacts::newId();
        contacts::all().push_back(c);
        app.push(std::make_unique<ContactEditScene>(c.id, true));
        break;
    }
    case Id::ShareMyCard:
        openApp<ContactsScene>(app);
        shareMyCard(app);
        break;
    case Id::NewNote: openApp<NotesScene>(app)->newTextNote(app); break;
    case Id::NewScribble: openApp<NotesScene>(app)->newScribbleNote(app); break;
    case Id::NewEvent: openApp<CalendarScene>(app)->newEvent(app); break;
    case Id::Agenda: openApp<CalendarScene>(app)->showAgenda(); break;
    case Id::NewTask: openApp<TodoScene>(app)->quickAdd(app); break;
    case Id::Upcoming: openApp<TodoScene>(app)->showTab(1); break;
    case Id::NewCountdown: openApp<CountdownsScene>(app)->startNew(app); break;
    case Id::NewHabit: openApp<HabitsScene>(app)->startNew(app); break;
    case Id::RecordMemo: openApp<MemosScene>(app)->recordNow(app); break;
    case Id::WriteJournal: openApp<JournalScene>(app)->writeToday(app); break;
    case Id::LevelSurface: openApp<LevelScene>(app)->showMode(LevelScene::Surface); break;
    case Id::LevelEdge: openApp<LevelScene>(app)->showMode(LevelScene::Edge); break;
    case Id::LevelAngle: openApp<LevelScene>(app)->showMode(LevelScene::Angle); break;
    case Id::Appearance: appearance(app); break;
    case Id::LockNow:
        if (lock::enabled()) {
            sound::play(Sfx::Close);
            app.lockNow();
        } else {
            app.toast("Set a lock in Settings first");
        }
        break;
    case Id::Advanced:
        openApp<SettingsScene>(app);
        app.push(std::make_unique<AdvancedScene>());
        break;
    case Id::NewList: openApp<ListsScene>(app)->newList(app); break;
    case Id::RecentList: openApp<ListsScene>(app)->openRecent(app); break;
    case Id::NewExpense: openApp<ExpensesScene>(app)->startNew(app); break;
    case Id::ExpensesThisMonth: openApp<ExpensesScene>(app)->showThisMonth(); break;
    case Id::StartSharing: openApp<TransferScene>(app)->startSharing(); break;
    case Id::NewLogin: openApp<PasswordsScene>(app)->requestNew(); break;   // after its password
    case Id::GeneratePassword:
        if (app.depth() > 1) app.goHome();
        openGenerator(app);
        break;
    case Id::ShowCodes: openApp<CodesScene>(app); break;
    case Id::AddCode: openApp<CodesScene>(app)->requestAdd(); break;
    case Id::ScanQr: openApp<QrScannerScene>(app); break;   // it opens scanning
    case Id::PlaySolitaire: openApp<GamesScene>(app)->open(app, games::find("solitaire")); break;
    case Id::BeamReceive:
        openApp<BeamScene>(app);
        beamui::receiveSheet(app);
        break;
    }
}

void openApp(App& app, const char* name)
{
    const int i = apps::find(name);
    if (i < 0) return;
    if (app.depth() > 1) app.goHome();
    sound::play(Sfx::Open);
    app.push(apps::create(i));
}

void toggleStopwatch(App& app)
{
    Stopwatch& sw = services::stopwatch();
    const s64 now = (s64)rtc::nowMs();
    if (sw.running) {
        sw.accumulatedMs += now - sw.startMs;
        sw.running = false;
    } else {
        sw.startMs = now;
        sw.running = true;
    }
    services::saveStopwatch();
    sound::play(Sfx::Toggle);
    char t[24], msg[48];
    rtc::formatDuration(t, sizeof t, sw.elapsed(now), true);
    snprintf(msg, sizeof msg, sw.running ? "Stopwatch running (%s)" : "Stopwatch stopped at %s", t);
    app.toast(msg);
}

} // namespace quick
