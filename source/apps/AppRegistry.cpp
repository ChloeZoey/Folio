#include "apps/AppRegistry.hpp"

#include <strings.h>

#include "apps/BeamScene.hpp"
#include "qr/QrScannerScene.hpp"
#include "apps/CalculatorScene.hpp"
#include "apps/DataStores.hpp"
#include "apps/ExpenseStore.hpp"
#include "apps/JournalStore.hpp"
#include "apps/ListStore.hpp"
#include "apps/MemoStore.hpp"
#include "apps/CalendarScene.hpp"
#include "apps/CodesScene.hpp"
#include "apps/PasswordsScene.hpp"
#include "apps/ClockScene.hpp"
#include "apps/ContactsScene.hpp"
#include "apps/LevelScene.hpp"
#include "apps/CountdownsScene.hpp"
#include "apps/ExpensesScene.hpp"
#include "apps/HabitsScene.hpp"
#include "apps/JournalScene.hpp"
#include "apps/ListsScene.hpp"
#include "apps/MemosScene.hpp"
#include "apps/NotesScene.hpp"
#include "apps/SettingsScene.hpp"
#include "apps/StopwatchScene.hpp"
#include "apps/TimerScene.hpp"
#include "apps/TodoScene.hpp"
#include "apps/TransferScene.hpp"
#include "apps/TunerScene.hpp"
#include "core/Busy.hpp"
#include "games/GamesScene.hpp"
#include "core/DebugOpen.hpp"
#include "scenes/PlaceholderScene.hpp"
#include "ui/Theme.hpp"

using theme::hex;

namespace {

const AppInfo kApps[] = {
    // The default launcher order (rows of four, 12 to a page). Page 1, everyday:
    // plan and write; time and quick tools; personal records and security.
    // Page 2: trackers; share and utilities; Games; Settings last. Saved custom
    // orders (launcher.json) keep theirs; apps they lack join at the end.
    {"Calendar", "Month, week and agenda views of everything that's coming up.",
     IconId::Calendar, hex(0xFF8282), hex(0xDB4343), 5,
     {"Month / week / agenda", "Repeating events", "Shows to-dos and birthdays", nullptr}},
    {"To-Do", "Tasks with priorities, due dates and a satisfying checkbox.",
     IconId::Todo, hex(0x48DCCD), hex(0x12A194), 4,
     {"Today / Upcoming / Someday", "Priorities 1-5", "Due dates on Calendar", nullptr}},
    {"Notes", "Typed notes and freehand scribbles on the touch screen.",
     IconId::Notes, hex(0xFFD95C), hex(0xEFA712), 4,
     {"Text notes with keyboard", "Scribble pages", "Categories and pins", nullptr}},
    {"Lists", "Checklists for groceries, packing and shopping.",
     IconId::Lists, hex(0x86A8E0), hex(0x3E5F9E), 7,
     {"Several named lists", "Check off, sinks to Done", "Quantities and reordering", "Uncheck all to reuse"}},
    {"Clock", "World clocks, alarms and a bedside nightstand mode.",
     IconId::Clock, hex(0x5AB0F5), hex(0x2B72D2), 2,
     {"Big 3D clock face", "Alarms with snooze", "World clocks", "Nightstand mode"}},
    {"Timer", "Countdown timers and a Pomodoro focus timer that keep running in the background.",
     IconId::Timer, hex(0xFFB259), hex(0xF0761C), 2,
     {"Several timers at once", "Quick presets", "Pomodoro focus cycles", "Progress ring"}},
    {"Calculator", "A printing-tape calculator with a scientific mode.",
     IconId::Calculator, hex(0x7E8DA3), hex(0x46536A), 2,
     {"Proper order of operations", "Scrollable tape history", "Scientific functions", nullptr}},
    {"Contacts", "Your address book, with birthdays on the calendar.",
     IconId::Contacts, hex(0xBB95F4), hex(0x7D4ED3), 4,
     {"A-Z quick scroll rail", "Phones, emails, addresses", "Birthdays in Calendar", ".vcf import/export"}},
    {"Journal", "A page a day: how it went, how it felt, and what you wrote a year ago.",
     IconId::Journal, hex(0xD8A47F), hex(0x9C5B34), 7,
     {"One entry a day, with a mood", "Month view by mood", "Writing streaks", "On this day"}},
    {"Expenses", "Track spending against a monthly budget, by category.",
     IconId::Expenses, hex(0xE48FA0), hex(0xA03A55), 7,
     {"Quick add with a keypad", "Monthly budget, left per day", "Categories and 6-month chart", "CSV export"}},
    {"Passwords", "Saved logins behind their own password, and a password generator.",
     IconId::Key, hex(0x6E7F96), hex(0x2B3748), 7,
     {"Its own password", "Hidden until you tap Show", "Generator: random or words", "Find by title"}},
    {"2FA Codes", "Two-factor sign-in codes from the 3DS clock, behind their own password.",
     IconId::Shield, hex(0xD9C24E), hex(0x8C7710), 7,
     {"Time-based and counter codes", "Secret key or otpauth link", "UTC clock and correction", "Its own password"}},
    {"Habits", "A daily habit tracker with streaks and a month heat map.",
     IconId::Habits, hex(0x9AA8FF), hex(0x4A5BD8), 7,
     {"Daily or N times a week", "Streaks and best streaks", "Month heat map", "Log yesterday too"}},
    {"Countdowns", "Days until the next big thing, or since the last one.",
     IconId::Countdowns, hex(0xF68DC4), hex(0xD1418F), 7,
     {"Days until / days since", "Yearly birthdays, anniversaries", "Big 3D countdown on top", nullptr}},
    {"Stopwatch", "Precise timing with laps, best and worst highlighted.",
     IconId::Stopwatch, hex(0x63D98F), hex(0x23A257), 2,
     {"1/100 s readout", "Lap list with best/worst", "Big touch buttons +  ", nullptr}},
    {"Voice", "Voice memos recorded with the microphone.",
     IconId::Mic, hex(0xFF7AB6), hex(0xD63384), 7,
     {"Up to 10 minutes each", "Waveform and scrubbing", "Encrypted with your data", nullptr}},
    {"QR Scanner", "Read QR codes with the outer camera, and show your own for a phone to scan.",
     IconId::Qr, hex(0x38B6D6), hex(0x0F7896), 7,
     {"Links, contacts, events, Wi-Fi", "2FA setup codes to 2FA Codes", "Make a code for a phone", "Nothing kept: no history"}},
    {"Transfer", "Read, download and add to your Folio from a browser on the same Wi-Fi.",
     IconId::Transfer, hex(0xD58BF0), hex(0x9A43C9), 7,
     {"Pairing code each time", "Notes, journal, lists and more", ".vcf, .ics, .csv and backups", "Type notes on a keyboard"}},
    {"Beam", "Send a note, contact, event, to-do or list to a nearby 3DS or a Palm, or receive one.",
     IconId::Beam, hex(0xFF9478), hex(0xE2553A), 7,
     {"Nearby 3DS, with a code", "Infrared, 3DS to 3DS", "Palm beaming (experimental)", "See it before it's added"}},
    {"Level", "A bubble level, an edge level and an angle finder.",
     IconId::Level, hex(0xC2E85A), hex(0x6FA819), 7,
     {"Bubble level, lying flat", "Edge level for pictures", "Angle between two surfaces", "Calibrate on a flat surface"}},
    {"Tuner", "A chromatic tuner from the microphone, and a metronome.",
     IconId::Tuner, hex(0xF5C04A), hex(0xC7820E), 7,
     {"Note, octave and cents", "Guitar strings, A4 430-450 Hz", "Metronome 30-250 BPM", "Tap tempo, accented beat"}},
    {"Games", "Solitaire, Sudoku, Mines, Word guess and Bricks, with your progress saved.",
     IconId::Games, hex(0x3CBF7E), hex(0x0C7050), 7,
     {"Solitaire: turn 1 or 3", "Unlimited undo", "Best times and stats", "Saved when you leave"}},
    {"Settings", "Themes, clock format, and the password lock.",
     IconId::Settings, hex(0xB9C4CF), hex(0x7F8C99), 6,
     {"PIN, pattern or password", "Light / dark themes", "12 / 24-hour clock", nullptr}},
};

} // namespace

namespace apps {

int count() { return (int)(sizeof kApps / sizeof kApps[0]); }
const AppInfo& get(int index) { return kApps[index]; }

int find(const char* name)
{
    for (int i = 0; i < count(); i++)
        if (strcasecmp(kApps[i].name, name) == 0) return i;
    return -1;
}

namespace {
// An app's data is read (and decrypted) the first time the app opens. With a
// year or two of notes or journal entries that takes a moment on the console:
// do it behind the "please wait" popup (shown only if it is slow) rather than
// freezing the launcher. Loaded stores return at once.
void preload(IconId icon)
{
    void (*load)() = nullptr;
    switch (icon) {
    case IconId::Todo: load = [] { todos::all(); }; break;
    case IconId::Contacts: load = [] { contacts::all(); }; break;
    case IconId::Notes: load = [] { notes::all(); }; break;
    case IconId::Calendar: load = [] { events::all(); contacts::all(); todos::all(); }; break;
    case IconId::Countdowns: load = [] { countdowns::all(); }; break;
    case IconId::Habits: load = [] { habits::all(); }; break;
    case IconId::Mic: load = [] { memos::all(); }; break;
    case IconId::Journal: load = [] { journal::all(); }; break;
    case IconId::Lists: load = [] { lists::all(); }; break;
    case IconId::Expenses: load = [] { expenses::all(); }; break;
    default: return;
    }
    busy::run("Opening", [load](const Progress&) { load(); });
}
} // namespace

std::unique_ptr<Scene> create(int index)
{
    const AppInfo& info = kApps[index];
    preload(info.icon);
    switch (info.icon) {
    case IconId::Clock: return std::make_unique<ClockScene>();
    case IconId::Timer: return std::make_unique<TimerScene>();
    case IconId::Stopwatch: return std::make_unique<StopwatchScene>();
    case IconId::Calculator: return std::make_unique<CalculatorScene>();
    case IconId::Todo: return std::make_unique<TodoScene>();
    case IconId::Contacts: return std::make_unique<ContactsScene>();
    case IconId::Notes: return std::make_unique<NotesScene>();
    case IconId::Calendar: return std::make_unique<CalendarScene>();
    case IconId::Settings: return std::make_unique<SettingsScene>();
    case IconId::Level: return std::make_unique<LevelScene>();
    case IconId::Countdowns: return std::make_unique<CountdownsScene>();
    case IconId::Habits: return std::make_unique<HabitsScene>();
    case IconId::Mic: return std::make_unique<MemosScene>();
    case IconId::Journal: return std::make_unique<JournalScene>();
    case IconId::Lists: return std::make_unique<ListsScene>();
    case IconId::Expenses: return std::make_unique<ExpensesScene>();
    case IconId::Transfer: return std::make_unique<TransferScene>();
    case IconId::Key: return std::make_unique<PasswordsScene>();
    case IconId::Shield: return std::make_unique<CodesScene>();
    case IconId::Beam: return std::make_unique<BeamScene>();
    case IconId::Qr: return std::make_unique<QrScannerScene>();
    case IconId::Games: return std::make_unique<GamesScene>();
    case IconId::Tuner: return std::make_unique<TunerScene>(debugFlag("/metronome") ? TunerScene::MetronomeTab : TunerScene::TunerTab);
    default:
        return std::make_unique<PlaceholderScene>(info);
    }
}

} // namespace apps
