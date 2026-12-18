#pragma once
// Backups of all Folio data (settings, alarms, tasks, contacts, notes,
// scribbles, events...) into sdmc:/3ds/Folio/backups/<yyyy-mm-dd_hhmm>/.
// Files are copied byte for byte, so encrypted data stays encrypted.
// create() and restore() wait until the copies are on the card, which takes
// a while: run them with App::runBusy.

#include <string>
#include <vector>

#include "core/Busy.hpp"

namespace backup {

// Returns the new backup's name, or "" on failure.
std::string create(int* fileCount = nullptr, const char* suffix = "", const Progress& progress = Progress());
std::vector<std::string> list();             // newest first
// The data files a backup copies, relative to the data folder
// ("todos.json", "scribbles/3.bin", "memos/2.wav", "memos/3.opus").
std::vector<std::string> files();
// Replaces the current data with a backup (after making a safety backup).
// The app should restart afterwards so everything reloads.
bool restore(const std::string& name, int* fileCount = nullptr, const Progress& progress = Progress());
std::string describe(const std::string& name);   // "Dec 16, 2026 at 8:27 PM"

} // namespace backup
