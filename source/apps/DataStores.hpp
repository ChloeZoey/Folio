#pragma once
// Data for the PDA apps: tasks, contacts and notes. Each collection is
// loaded on first use and saved as one JSON file on the SD card.

#include <string>
#include <vector>

#include "core/Busy.hpp"

// ---------------------------------------------------------------- To-Do
struct Task {
    int id = 0;
    std::string title;
    std::string notes;
    int priority = 3;      // 1 (highest) .. 5
    int due = 0;           // packed yyyymmdd, 0 = someday
    bool done = false;
    int doneOn = 0;        // packed date it was checked off
};

namespace todos {
std::vector<Task>& all();
void save();
int newId();
Task* find(int id);
enum Group { Today, Upcoming, Someday, Done };
Group groupOf(const Task& t);                       // overdue counts as Today
std::vector<int> inGroup(Group g);                  // indices, sorted for display
}

// ---------------------------------------------------------------- Contacts
struct Contact {
    int id = 0;
    std::string first, last, company;
    std::string mobile, home, work;   // phone numbers
    std::string email;
    std::string address;              // may contain newlines
    int birthday = 0;                 // packed; year 0 = unknown year
    std::string notes;

    std::string displayName() const;  // "First Last", or company, or "No name"
    std::string sortKey() const;      // last name first, lowercase
};

namespace contacts {
std::vector<Contact>& all();          // kept sorted by sortKey
void save();
void sort();
int newId();
Contact* find(int id);
// vCard 3.0 interchange with sdmc:/3ds/Folio/contacts.vcf
bool exportVcf(int* count, const Progress& progress = Progress());
bool importVcf(int* count, const Progress& progress = Progress());   // adds contacts not already present
std::string vcfPath();
std::string vcfText(const Progress& progress = Progress());   // all contacts as vCard 3.0 (what exportVcf writes)
}

// ---------------------------------------------------------------- Notes
struct Note {
    int id = 0;
    std::string body;          // first line doubles as the title
    int category = 0;          // index into notes::categories()
    bool pinned = false;
    long long modified = 0;    // console-clock ms
    bool scribble = false;     // body unused; strokes live in scribbles/<id>.bin

    // Both are cut short (whole characters) for one-line display: a note can
    // be many kilobytes, more than a frame can draw.
    std::string title() const;
    std::string preview() const;   // text after the first line, newlines as spaces
};

namespace notes {
std::vector<Note>& all();      // pinned first, then most recently modified
void save();
void sort();
int newId();
Note* find(int id);
const std::vector<std::string>& categories();   // "Unfiled", "Personal", "Business", "Ideas"
}

// ---------------------------------------------------------------- Calendar
struct Event {
    int id = 0;
    std::string title;
    std::string notes;
    int date = 0;              // packed; first occurrence
    bool allDay = false;
    int start = 9 * 60;        // minutes after midnight
    int end = 10 * 60;
    int repeat = 0;            // see events::Repeat
    int color = 3;             // index into the calendar palette
};

namespace events {
enum Repeat { None, Daily, Weekly, Monthly, Yearly, kRepeatCount };
std::vector<Event>& all();
void save();
int newId();
Event* find(int id);
bool occursOn(const Event& e, int packedDate);
const char* repeatName(int r);
}

// ---------------------------------------------------------------- Countdowns
struct Countdown {
    int id = 0;
    std::string title;
    int date = 0;              // packed; the event (or the first time, for yearly)
    bool hasTime = false;
    int time = 9 * 60;         // minutes after midnight, if hasTime
    bool yearly = false;       // birthdays, anniversaries: rolls to the next year
    int color = 0;             // index into the Countdowns palette
};

namespace countdowns {
std::vector<Countdown>& all();
void save();
int newId();
Countdown* find(int id);
}

// ---------------------------------------------------------------- Habits
struct Habit {
    int id = 0;
    std::string name;
    int color = 0;             // index into the Habits palette
    int perWeek = 0;           // 0 = daily, 1-6 = times a week
    int created = 0;           // packed date
    std::vector<long> days;    // completions, sorted day numbers (see apps/TrackerMath.hpp)
};

namespace habits {
std::vector<Habit>& all();     // in the user's order
void save();
int newId();
Habit* find(int id);
}

// ---------------------------------------------------------------- All data
namespace datastores {
// Loads every store and scribble file, runs `switchKeys` (which changes the
// encryption setting or key), then writes everything back. Fails without
// writing anything if some file can't be read first. Voice memo audio is
// checked first and rewritten afterwards, file by file (see
// memos::convertAfterRekey). Slow: run it with App::runBusy (switchKeys gets
// its share of the progress bar).
bool rekey(void (*switchKeys)(void* ctx, const Progress& progress), void* ctx, const Progress& progress = Progress());
std::string scribbleFile(int noteId);   // "scribbles/<id>.bin"
}
