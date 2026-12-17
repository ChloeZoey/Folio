#pragma once
// SD card file access. All PocketOS data lives under sdmc:/3ds/PocketOS/.
//
// Writes are atomic: data goes to "<file>.tmp" first and only replaces the
// real file once fully written, so a crash or dead battery mid-save can't
// leave a half-written file behind.
//
// Writes and removals happen in the background (SD access is slow on the
// console and would freeze the UI): they return at once and are carried out
// in order by a worker thread. Reads and exists() see pending changes, so
// callers can't tell the difference. flush() waits until everything is on
// the card (before backups, exit, sleep and the HOME menu).

#include <string>
#include <vector>

namespace storage {

bool init();                                   // creates the data folders, starts the writer
void shutdown();                               // flushes and stops the writer
void flush();                                  // waits for pending writes
std::string path(const std::string& name);    // "notes/1.json" -> full SD path

bool readText(const std::string& fullPath, std::string& out);
bool writeTextAtomic(const std::string& fullPath, const std::string& data);
bool readBytes(const std::string& fullPath, std::vector<unsigned char>& out);
bool writeBytesAtomic(const std::string& fullPath, const void* data, size_t size);

bool exists(const std::string& fullPath);
bool removeFile(const std::string& fullPath);   // background; true if queued
bool makeDir(const std::string& fullPath);
std::vector<std::string> listDir(const std::string& fullPath);   // file names only (flushes first)

} // namespace storage
