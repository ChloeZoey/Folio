#pragma once
// Journal entries: one per day, kept in journal.json (encrypted with the
// rest of your data when encryption is on; see core/PrivateStore.hpp).
//
// journal.json is an array, newest first:
//   [{"date": 20261216, "mood": 4, "text": "...", "modified": 1797000000000}]
// mood: 0 = none, 1 Awful, 2 Bad, 3 Okay, 4 Good, 5 Great.

#include <string>
#include <vector>

#include "core/SecureMem.hpp"

struct JournalEntry {
    int date = 0;              // packed yyyymmdd; one entry per date
    int mood = 0;              // 0 = none, 1..kMoods
    SecureString text;         // wipes itself: the journal can be password-protected
    long long modified = 0;    // console-clock ms
};

namespace journal {

constexpr int kMoods = 5;

std::vector<JournalEntry>& all();    // newest first
void save();                         // in the background (storage worker)
JournalEntry* find(int date);
// The entry for `date`, made (empty) if there is none. Keeps the order, so
// pointers and references from earlier calls may move.
JournalEntry& entryFor(int date);
void remove(int date);
std::vector<int> dates();            // newest first
bool blocked();                      // couldn't be read: saving is refused

// Optional password protection (core/AppVault, journal.vault). While the
// journal is protected and not unlocked in the Journal app, all() is empty and
// nothing is saved: Find, the home screen, Transfer and the rest see nothing.
bool isProtected();
bool locked();                       // protected and not unlocked
void unload();                       // forget (wipe) the entries; the next all() reads again
SecureString toText();               // the entries as journal.json holds them
// Removing protection: writes journal.json (through PrivateStore, waits for
// the card) and reads it back. False if it didn't land intact.
bool writePlainFile(const std::string& text);

} // namespace journal
