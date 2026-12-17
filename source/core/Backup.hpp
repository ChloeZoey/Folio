#pragma once
// Backups of all PocketOS data (settings, alarms, tasks, contacts, notes,
// scribbles, events...) into sdmc:/3ds/PocketOS/backups/<yyyy-mm-dd_hhmm>/.
// Files are copied byte for byte, so encrypted data stays encrypted.

#include <string>
#include <vector>

namespace backup {

// Returns the new backup's name, or "" on failure.
std::string create(int* fileCount = nullptr, const char* suffix = "");
std::vector<std::string> list();             // newest first
// Replaces the current data with a backup (after making a safety backup).
// The app should restart afterwards so everything reloads.
bool restore(const std::string& name, int* fileCount = nullptr);
std::string describe(const std::string& name);   // "Dec 16, 2026 at 8:27 PM"

} // namespace backup
